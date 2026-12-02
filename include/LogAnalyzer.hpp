
/**
 * @file LogAnalyzer.hpp
 * @brief Deklaration der Klasse LogAnalyzer und zugehöriger Datenstrukturen zur Protokollanalyse.
 * @author Gerhard
 */

#pragma once

#include <string>
#include <vector>
#include <filesystem>

/**
 * @struct LogEntry
 * @brief Repräsentiert eine einzelne analysierte Logzeile mit Zeitstempel und Schweregrad.
 */
struct LogEntry {
    /**
     * @enum Level
     * @brief Schweregrad des Log-Eintrags.
     */
    enum class Level {
        Info,
        Warning,
        Error,
        Debug,
        Unknown
    };

    Level level = Level::Unknown;   ///< Erkannter Schweregrad
    int line_number = 0;           ///< Zeilennummer in der Protokolldatei
    std::string timestamp;         ///< Extrahierter Zeitstempel (falls vorhanden)
    std::string message;           ///< Extrahierte Log-Nachricht
    std::string raw_line;          ///< Vollständiger Originaltext der Zeile
};

/**
 * @struct LogSummary
 * @brief Aggregierte Zusammenfassung einer Log-Analyse inklusive Zähler und Fehlerliste.
 */
struct LogSummary {
    size_t total_lines = 0;        ///< Gesamtzahl geprüfter Zeilen
    size_t info_count = 0;         ///< Anzahl Info-Meldungen
    size_t warning_count = 0;      ///< Anzahl Warnungen
    size_t error_count = 0;        ///< Anzahl Fehler
    size_t debug_count = 0;        ///< Anzahl Debug-Meldungen

    std::vector<LogEntry> issues;  ///< Liste aller identifizierten Probleme (Warnungen & Fehler)
};

/**
 * @class LogAnalyzer
 * @brief Analysiert Protokolldaten aus Zeichenketten oder Dateien und generiert textuelle Berichte.
 */
class LogAnalyzer {
public:
    /**
     * @brief Standardkonstruktor.
     */
    LogAnalyzer() = default;

    /**
     * @brief Analysiert einen mehrzeiligen String auf Log-Meldungen und Schweregrade.
     * @param log_content Zu analysierender Textinhalt.
     * @return LogSummary mit statistischen Daten und extrahierten Fehlern/Warnungen.
     */
    LogSummary analyze_string(const std::string& log_content) const;

    /**
     * @brief Liest eine Protokolldatei ein und analysiert ihren Inhalt.
     * @param file_path Dateipfad zur Logdatei.
     * @return LogSummary mit dem Analyseergebnis.
     */
    LogSummary analyze_file(const std::filesystem::path& file_path) const;

    /**
     * @brief Formatiert eine Zusammenfassung als lesbaren Textbericht.
     * @param summary Zu formatierende Analyse-Zusammenfassung.
     * @param source_name Bezeichner der Logquelle zur Anzeige im Bericht.
     * @return Formatierter Bericht als std::string.
     */
    std::string generate_report(const LogSummary& summary, const std::string& source_name = "Log") const;

private:
    /**
     * @brief Parst eine einzelne Zeile und ermittelt Zeitstempel und Schweregrad.
     * @param line Zu untersuchende Zeile.
     * @param line_number Zeilennummer.
     * @return LogEntry mit extrahierten Attributen.
     */
    LogEntry parse_line(const std::string& line, int line_number) const;
};
