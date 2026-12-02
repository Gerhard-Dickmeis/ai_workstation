/**
 * @file LogManager.h
 * @brief Deklaration der Klasse LogManager zur zentralen Protokollierung und Umleitung von Standard-Streams.
 * @author Gerhard Dickmeis
 * @date 2026-03-30
 *
 * ================================================================================
 * LIZENZ- UND HAFTUNGSAUSSCHLUSS-VEREINBARUNG
 * ================================================================================
 *
 * Dieses Projekt ist freie Open-Source-Software, lizenziert unter den Bedingungen 
 * der MIT-Lizenz.
 *
 * WICHTIGER HINWEIS ZUM HAFTUNGSAUSSCHLUSS:
 * Die Bereitstellung dieser Software erfolgt unentgeltlich und "wie besehen" (AS IS).
 * Der Autor übernimmt keinerlei Gewährleistung oder Garantie für Richtigkeit,
 * Funktionsfähigkeit oder Vollständigkeit. Die Nutzung erfolgt auf eigenes Risiko.
 *
 * ================================================================================
 */

#pragma once

#include <string>
#include <functional>
#include <memory>
#include <mutex>
#include <iostream>
#include <streambuf>

namespace core {

/**
 * @class LogStreamBuf
 * @brief Benutzerdefinierter Stream-Puffer zur Kapselung und Umleitung von Ausgabeströmen.
 *
 * Fängt Ausgaben von Streams wie std::cout oder std::cerr ab, leitet sie an einen
 * registrierten Callback weiter und synchronisiert optional mit dem ursprünglichen Puffer.
 */
class LogStreamBuf : public std::streambuf {
public:
    /// Callback-Typ für weitergeleitete Textfragmente
    using OutputCallback = std::function<void(const std::string&)>;

    /**
     * @brief Konstruktor für LogStreamBuf.
     * @param originalBuf Zeiger auf den ursprünglichen streambuf der Konsole.
     * @param callback Callback zur Weiterleitung von Textausgaben.
     */
    LogStreamBuf(std::streambuf* originalBuf, OutputCallback callback);

    /**
     * @brief Destruktor. Flusht verbleibende Pufferinhalte.
     */
    ~LogStreamBuf() override;

protected:
    /**
     * @brief Fängt einzelne Zeichen ab.
     * @param ch Das zu schreibende Zeichen.
     * @return Das geschriebene Zeichen oder EOF.
     */
    int_type overflow(int_type ch) override;

    /**
     * @brief Schreibt Blöcke von Zeichen.
     * @param s Zeiger auf den Zeichenpuffer.
     * @param count Anzahl der Zeichen.
     * @return Anzahl der geschriebenen Zeichen.
     */
    std::streamsize xsputn(const char_type* s, std::streamsize count) override;

    /**
     * @brief Synchronisiert Pufferinhalte und leert den Zwischenspeicher.
     * @return 0 bei Erfolg.
     */
    int sync() override;

private:
    std::streambuf* m_originalBuf{nullptr}; ///< Originaler Konsolenpuffer
    OutputCallback m_callback;              ///< Ziel-Callback für Textausgaben
    std::string m_buffer;                   ///< Puffer für akkumulierte Fragmente
    std::mutex m_mutex;                     ///< Thread-Sicherheit bei parallelen Stream-Zugriffen
};

/**
 * @class LogManager
 * @brief Zentraler Manager für Logausgaben und Umleitung von std::cout / std::cerr in die GUI.
 *
 * Bietet Singleton-Zugriff, thread-sichere Registrierung von Callbacks und die Möglichkeit,
 * Standard-Streams transparent auf das Log-Fenster umzuleiten.
 */
class LogManager {
public:
    /// Callback-Signatur für protokollierte Meldungen
    using LogCallback = std::function<void(const std::string& message)>;

    /**
     * @brief Liefert die globale Singleton-Instanz des LogManagers.
     * @return Referenz auf die LogManager-Instanz.
     */
    static LogManager& getInstance();

    /**
     * @brief Registriert einen Callback zur Entgegennahme von Log-Nachrichten (z. B. GUI-Logfenster).
     * @param callback Die aufzurufende Funktion bei neuen Log-Einträgen.
     */
    void setLogCallback(LogCallback callback);

    /**
     * @brief Entfernt den registrierten Log-Callback.
     */
    void clearLogCallback();

    /**
     * @brief Sendet eine Nachricht an den registrierten Log-Callback und die Konsole.
     * @param message Die auszugebende Nachricht.
     */
    void log(const std::string& message);

    /**
     * @brief Sendet eine formatierte Info-Nachricht.
     * @param message Die Info-Nachricht.
     */
    void logInfo(const std::string& message);

    /**
     * @brief Sendet eine formatierte Warnung.
     * @param message Die Warnung.
     */
    void logWarning(const std::string& message);

    /**
     * @brief Sendet eine formatierte Fehlermeldung.
     * @param message Die Fehlermeldung.
     */
    void logError(const std::string& message);

    /**
     * @brief Aktiviert die transparente Umleitung von std::cout und std::cerr auf den LogManager.
     */
    void enableStreamRedirection();

    /**
     * @brief Deaktiviert die Umleitung und stellt die originalen Stream-Puffer wieder her.
     */
    void disableStreamRedirection();

    /**
     * @brief Prüft, ob die Stream-Umleitung derzeit aktiv ist.
     * @return true wenn aktiv, andernfalls false.
     */
    bool isStreamRedirectionEnabled() const;

private:
    LogManager();
    ~LogManager();

    LogManager(const LogManager&) = delete;
    LogManager& operator=(const LogManager&) = delete;

    /**
     * @brief Verteilt eine Nachricht thread-sicher an den registrierten Callback.
     * @param message Die zu verteilende Nachricht.
     */
    void dispatch(const std::string& message);

    mutable std::mutex m_mutex;                        ///< Synchronisation für Callback und Stream-Status
    LogCallback m_logCallback;                         ///< Aktiver GUI-Callback

    bool m_redirectionEnabled{false};                  ///< Flag, ob Streams umgeleitet sind
    std::streambuf* m_origCoutBuf{nullptr};            ///< Sicherung des Original-Cout-Puffers
    std::streambuf* m_origCerrBuf{nullptr};            ///< Sicherung des Original-Cerr-Puffers
    std::unique_ptr<LogStreamBuf> m_coutStreamBuf;     ///< Umleitender Puffer für std::cout
    std::unique_ptr<LogStreamBuf> m_cerrStreamBuf;     ///< Umleitender Puffer für std::cerr
};

} // namespace core