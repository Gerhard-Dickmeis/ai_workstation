/**
 * @file VoiceEngine.hpp
 * @brief Deklaration der VoiceEngine-Klasse für Spracherkennung (STT) und Sprachausgabe (TTS).
 * @author Dein Name / Projektteam
 * @version 1.0
 */

#pragma once

#include <string>
#include <memory>
#include <functional>

namespace ai::voice {

/**
 * @class VoiceEngine
 * @brief Verwaltet die Sprachinteraktion (Speech-to-Text via Whisper und Text-to-Speech via Piper).
 *
 * Nutzt das Pimpl-Idiom, um externe Abhängigkeiten (z. B. whisper.cpp, piper, Audioschnittstellen)
 * aus dem öffentlichen Interface herauszuhalten. Unterstützt asynchrone Callbacks für
 * Transkriptionsergebnisse und Statusmeldungen.
 */
class VoiceEngine {
public:
    /**
     * @brief Callback-Typ für erkannten Text (wird asynchron aufgerufen).
     * @param text Der transkribierte Text.
     */
    using TranscriptionCallback = std::function<void(const std::string& text)>;

    /**
     * @brief Callback-Typ für Status- oder Fehlermeldungen (z. B. für Logs oder UI-Statusanzeigen).
     * @param status Die Status- oder Fehlermeldung als String.
     */
    using StatusCallback = std::function<void(const std::string& status)>;

    /**
     * @brief Konstruiert eine neue VoiceEngine-Instanz.
     * @param whisper_model_path Dateipfad zum Whisper-Modell für STT.
     * @param piper_model_path Dateipfad zum Piper-Modell für TTS.
     */
    VoiceEngine(const std::string& whisper_model_path,
                const std::string& piper_model_path);

    /**
     * @brief Destruktor. Gibt alle Audio- und Modellressourcen frei.
     */
    ~VoiceEngine();

    // Kopieren verbieten (RAII-Konform)
    VoiceEngine(const VoiceEngine&) = delete;
    VoiceEngine& operator=(const VoiceEngine&) = delete;

    /**
     * @brief Verschiebekonstruktor.
     */
    VoiceEngine(VoiceEngine&&) noexcept;

    /**
     * @brief Verschiebe-Zuweisungsoperator.
     */
    VoiceEngine& operator=(VoiceEngine&&) noexcept;

    /**
     * @brief Initialisiert die internen Engines und prüft die angegebenen Modellpfade.
     * @return true bei erfolgreicher Initialisierung, false bei Fehlern.
     */
    bool initialize();

    /**
     * @brief Startet die Mikrofonaufnahme und kontinuierliche Spracherkennung (STT).
     * @return true, falls die Aufnahme erfolgreich gestartet wurde, sonst false.
     */
    bool start_listening();

    /**
     * @brief Stoppt die Mikrofonaufnahme und beendet die Spracherkennung.
     */
    void stop_listening();

    /**
     * @brief Prüft, ob die Spracherkennung aktuell aktiv ist.
     * @return true, falls aktiv zugehört wird, sonst false.
     */
    bool is_listening() const;

    /**
     * @brief Wandelt Text in Sprache um und gibt ihn über das Standard-Ausgabegerät wieder (TTS).
     * @param text Der zu synthetisierende Text.
     */
    void speak(const std::string& text);

    /**
     * @brief Bricht eine laufende Sprachausgabe sofort ab.
     */
    void stop_speaking();

    /**
     * @brief Prüft, ob aktuell eine Sprachausgabe wiedergegeben wird.
     * @return true, wenn Sprache ausgegeben wird, sonst false.
     */
    bool is_speaking() const;

    /**
     * @brief Registriert einen Callback für fertig transkribierte Texte.
     * @param cb Die aufzurufende Funktion bei Vorliegen neuer Transkriptionen.
     */
    void set_transcription_callback(TranscriptionCallback cb);

    /**
     * @brief Registriert einen Callback für Status- und Fehlermeldungen.
     * @param cb Die aufzurufende Status-Callback-Funktion.
     */
    void set_status_callback(StatusCallback cb);

private:
    /**
     * @struct Impl
     * @brief Interne Implementierungsdetails (Pimpl-Idiom).
     */
    struct Impl;

    /// Zeiger auf die private Implementierung.
    std::unique_ptr<Impl> pimpl_;
};

} // namespace ai::voice