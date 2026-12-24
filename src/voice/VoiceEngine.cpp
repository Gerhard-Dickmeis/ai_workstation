/**
 * @file VoiceEngine.cpp
 * @brief Implementierung der VoiceEngine-Klasse zur Audioaufnahme, Spracherkennung (Whisper) und Sprachsynthese (Piper).
 *
 * Verwendet das Pimpl-Idiom, um externe Abhängigkeiten (wie die Whisper-C-API)
 * von Header-Dateien fernzuhalten. Die Audioaufnahme erfolgt extern über ALSA (arecord)
 * und die Sprachausgabe über Piper und ALSA (aplay).
 */

#include "voice/VoiceEngine.hpp"
#include "IniConfig.hpp"
#include "ConfigManager.hpp"
#include "core/I18n.h"
#include <whisper.h>
#include <iostream>
#include <thread>
#include <atomic>
#include <vector>
#include <fstream>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace ai::voice {

/**
 * @struct VoiceEngine::Impl
 * @brief Interne Implementierungsdetails der VoiceEngine (Pimpl-Idiom).
 */
struct VoiceEngine::Impl {
    std::string whisper_model_path;     ///< Dateipfad zum Whisper-Modell (*.bin).
    std::string piper_model_path;       ///< Dateipfad zum Piper-TTS-Modell (*.onnx).
    whisper_context* whisper_ctx = nullptr; ///< Zeiger auf den Whisper-C-API-Kontext.
    std::atomic<bool> is_listening{false};  ///< Gibt an, ob aktuell Audio aufgenommen wird.
    std::atomic<bool> is_speaking{false};   ///< Gibt an, ob aktuell Sprachausgabe aktiv ist.
    TranscriptionCallback transcription_cb; ///< Callback für fertige Transkriptionen.
    StatusCallback status_cb;               ///< Callback für Status- und Fehlermeldungen.
    std::thread worker_thread;              ///< Hintergrund-Thread für die Audioverarbeitung und Inferenz.
    FILE* record_process = nullptr;         ///< Prozess-Handle für die ALSA-Aufnahme (arecord).
    std::string temp_wav_path = "/tmp/ai_workstation_rec.wav"; ///< Pfad zur temporären Aufnahme-WAV-Datei.

    /**
     * @brief Sendet eine Statusaktualisierung an den registrierten Callback.
     * @param msg Die zu übermittelnde Statusnachricht.
     */
    void update_status(const std::string& msg) {
        if (status_cb) {
            status_cb(msg);
        }
    }
};

/**
 * @brief Konstruktor der VoiceEngine.
 * @param whisper_model_path Dateipfad zum Whisper-Modell.
 * @param piper_model_path Dateipfad zum Piper-Modell.
 */
VoiceEngine::VoiceEngine(const std::string& whisper_model_path,
                         const std::string& piper_model_path)
    : pimpl_(std::make_unique<Impl>()) {
    pimpl_->whisper_model_path = whisper_model_path;
    pimpl_->piper_model_path = piper_model_path;
}

/**
 * @brief Destruktor der VoiceEngine.
 *
 * Beendet laufende Aufnahme- oder Sprachausgabeprozesse und gibt
 * den Whisper-Kontext sauber frei.
 */
VoiceEngine::~VoiceEngine() {
    stop_listening();
    stop_speaking();
    
    if (pimpl_->whisper_ctx) {
        whisper_free(pimpl_->whisper_ctx);
        pimpl_->whisper_ctx = nullptr;
    }
}

VoiceEngine::VoiceEngine(VoiceEngine&&) noexcept = default;
VoiceEngine& VoiceEngine::operator=(VoiceEngine&&) noexcept = default;

/**
 * @brief Initialisiert die VoiceEngine und lädt das Whisper-Modell.
 * @return true bei erfolgreicher Initialisierung, false bei Fehlern.
 */
bool VoiceEngine::initialize() {
    pimpl_->update_status(_("Initialisiere Voice Engine..."));
    
    // Whisper-Modell über die native C-API laden
    struct whisper_context_params cparams = whisper_context_default_params();
    pimpl_->whisper_ctx = whisper_init_from_file_with_params(
        pimpl_->whisper_model_path.c_str(), cparams
    );
    
    if (!pimpl_->whisper_ctx) {
        pimpl_->update_status(_("Fehler: Konnte Whisper-Modell nicht laden: ") + pimpl_->whisper_model_path);
        return false;
    }
    
    pimpl_->update_status(_("Voice Engine erfolgreich initialisiert."));
    return true;
}

/**
 * @brief Startet die Audioaufnahme in einem separaten Hintergrund-Thread.
 *
 * Zeichnet PCM-Daten (16kHz, 16-bit Mono) mittels `arecord` auf. Nach Beenden
 * des Zuhörens wird die Transkription mit Whisper angestoßen.
 * @return true wenn die Aufnahme gestartet werden konnte, false wenn bereits aufgenommen wird.
 */
bool VoiceEngine::start_listening() {
    if (pimpl_->is_listening) {
        return false;
    }
    
    pimpl_->is_listening = true;
    pimpl_->update_status("Höre zu...");

    // Aufnahme in einem separaten Worker-Thread starten, damit die GUI nicht blockiert
    pimpl_->worker_thread = std::thread([this]() {
        // Starte arecord (ALSA) für 16kHz, 16-bit, Mono WAV
        std::string cmd = "arecord -f S16_LE -c 1 -r 16000 -t wav " + pimpl_->temp_wav_path + " 2>/dev/null";
        pimpl_->record_process = popen(cmd.c_str(), "w");
        
        // Warten, solange zugehört wird
        while (pimpl_->is_listening) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        // Aufnahme-Prozess sauber beenden
        if (pimpl_->record_process) {
            pclose(pimpl_->record_process);
            pimpl_->record_process = nullptr;
        }

        pimpl_->update_status(_("Transkribiere Audio..."));

        // WAV-Datei einlesen und PCM-Samples extrahieren
        std::ifstream file(pimpl_->temp_wav_path, std::ios::binary);
        if (!file.is_open()) {
            pimpl_->update_status(_("Fehler: Konnte Aufnahme-Datei nicht öffnen."));
            return;
        }

        // WAV-Header überspringen (44 Bytes) und PCM-Daten lesen
        file.seekg(44, std::ios::beg);
        std::vector<int16_t> pcm16;
        int16_t sample = 0;
        while (file.read(reinterpret_cast<char*>(&sample), sizeof(sample))) {
            pcm16.push_back(sample);
        }
        file.close();

        if (pcm16.empty()) {
            pimpl_->update_status(_("Keine Audio-Daten empfangen."));
            return;
        }

        // Umwandlung von int16_t PCM zu float (normalisiert auf [-1.0, 1.0] für Whisper)
        std::vector<float> pcmf32(pcm16.size());
        for (size_t i = 0; i < pcm16.size(); ++i) {
            pcmf32[i] = static_cast<float>(pcm16[i]) / 32768.0f;
        }

        // Whisper Inferenz ausführen
        if (pimpl_->whisper_ctx) {
            whisper_full_params wparams = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
            wparams.print_progress = false;
            wparams.print_special = false;
            wparams.print_realtime = false;
            wparams.print_timestamps = false;
            // ToDo noch auf die aktuelle Sprache einstellbar machen
            wparams.language = "de"; // Auf Deutsch einstellen oder "auto"

            if (whisper_full(pimpl_->whisper_ctx, wparams, pcmf32.data(), pcmf32.size()) == 0) {
                std::string full_text = "";
                const int n_segments = whisper_full_n_segments(pimpl_->whisper_ctx);
                for (int i = 0; i < n_segments; ++i) {
                    full_text += whisper_full_get_segment_text(pimpl_->whisper_ctx, i);
                }

                // Getrimmten Text über Callback an die GUI übergeben
                if (!full_text.empty() && pimpl_->transcription_cb) {
                    pimpl_->transcription_cb(full_text);
                }
                pimpl_->update_status(_("Bereit"));
            } else {
                pimpl_->update_status(_("Fehler bei Whisper-Inferenz."));
            }
        }
    });

    return true;
}

/**
 * @brief Beendet die aktuelle Audioaufnahme und wartet auf die Beendigung des Threads.
 */
void VoiceEngine::stop_listening() {
    if (!pimpl_->is_listening) {
        return;
    }
    
    pimpl_->is_listening = false;
    
    // Falls arecord noch läuft, Prozess per pkill / Signal stoppen oder pclose abwarten
    std::system("pkill arecord 2>/dev/null");

    if (pimpl_->worker_thread.joinable()) {
        pimpl_->worker_thread.join();
    }
}

/**
 * @brief Prüft, ob aktuell eine Audioaufnahme läuft.
 * @return true falls aufgenommen wird, sonst false.
 */
bool VoiceEngine::is_listening() const {
    return pimpl_->is_listening;
}

/**
 * @brief Synthetisiert und spricht den übergebenen Text mittels Piper und ALSA ab.
 *
 * Falls bereits eine Sprachausgabe aktiv ist, wird diese abgebrochen.
 * Die Wiedergabe erfolgt asynchron in einem separaten Thread.
 * @param text Der vorzulesende Text.
 */
void VoiceEngine::speak(const std::string& text) {
    if(pimpl_->is_speaking)
    {
        stop_speaking();
        return;
    }
    if (text.empty()) return;
    pimpl_->is_speaking = true;
//    pimpl_->update_status("Spreche: " + text);
    pimpl_->update_status(_("Spreche den angegebenen Text"));

    std::thread([this, text]() {
        std::string escaped_text = "";
        for (char c : text) {
            if (c == '\'') {
                escaped_text += "'\\''";
            } else {
                escaped_text += c;
            }
        }

        // Konfiguriertes Audiogerät aus der projekt.ini laden (Fallback auf plughw:2,0)
        IniConfig cfg;
        auto iniPath = ConfigManager::getConfigFile();
        cfg.load(iniPath.string());
        std::string audio_device = cfg.get("Voice", "AudioOutputDevice", "plughw:2,0");

        // Pipeline mit explizitem ALSA-Gerät (-D ...)
        std::string cmd = "echo '" + escaped_text + "' | piper --model " + pimpl_->piper_model_path + 
                          " --output-raw | aplay -D " + audio_device + " -r 22050 -f S16_LE -t raw";
        
        int result = std::system(cmd.c_str());
        if (result != 0) {
            pimpl_->update_status(_("Fehler: Sprachausgabe fehlgeschlagen (Code: ") + std::to_string(result) + ")");
        }

        pimpl_->is_speaking = false;
        pimpl_->update_status(_("Bereit"));
    }).detach();
}

/**
 * @brief Bricht die laufende Sprachausgabe ab.
 */
void VoiceEngine::stop_speaking() {
    pimpl_->is_speaking = false;
    std::system("pkill piper 2>/dev/null");
    //std::cout << "VoiceEngine::stop_speaking ausgelöst\n";
}

/**
 * @brief Prüft, ob aktuell eine Sprachausgabe erfolgt.
 * @return true falls gesprochen wird, sonst false.
 */
bool VoiceEngine::is_speaking() const {
    return pimpl_->is_speaking;
}

/**
 * @brief Setzt die Rückruffunktion für erkannte Transkriptionsergebnisse.
 * @param cb Callback, der den transkribierten Text empfängt.
 */
void VoiceEngine::set_transcription_callback(TranscriptionCallback cb) {
    pimpl_->transcription_cb = std::move(cb);
}

/**
 * @brief Setzt die Rückruffunktion für Statusmeldungen.
 * @param cb Callback, der Statusaktualisierungen als String empfängt.
 */
void VoiceEngine::set_status_callback(StatusCallback cb) {
    pimpl_->status_cb = std::move(cb);
}

} // namespace ai::voice