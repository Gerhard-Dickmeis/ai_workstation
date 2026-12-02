
/**
 * @file LogAnalyzer.cpp
 * @brief Implementierung der Log-Parsing- und Berichtsmethoden für LogAnalyzer.
 * @author Gerhard
 */

#include "LogAnalyzer.hpp"
#include <fstream>
#include <sstream>
#include <regex>
#include <iomanip>

/**
 * @brief Parst eine einzelne Zeile auf Zeitstempel und Log-Level.
 * @param line Untersuchte Textzeile.
 * @param line_number Zeilennummer in der Quelle.
 * @return Strukturierte Repräsentation als LogEntry.
 */
LogEntry LogAnalyzer::parse_line(const std::string& line, int line_number) const {
    LogEntry entry;
    entry.line_number = line_number;
    entry.raw_line = line;

    // Optionaler Zeitstempel (z. B. YYYY-MM-DD HH:MM:SS oder DD.MM.YYYY HH:MM)
    std::regex ts_regex(R"((\d{4}-\d{2}-\d{2}[ T]\d{2}:\d{2}:\d{2}|\d{2}\.\d{2}\.\d{4}\s+\d{2}:\d{2}))");
    std::smatch ts_match;
    if (std::regex_search(line, ts_match, ts_regex)) {
        entry.timestamp = ts_match.str();
    }

    // Klassifikation nach Schweregrad
    std::string upper_line = line;
    for (char& c : upper_line) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }

    if (upper_line.find("[!]") != std::string::npos ||
        upper_line.find("ERROR") != std::string::npos ||
        upper_line.find("FATAL") != std::string::npos ||
        upper_line.find("FAILED") != std::string::npos ||
        upper_line.find("FEHLER") != std::string::npos) {
        entry.level = LogEntry::Level::Error;
    } else if (upper_line.find("[?]") != std::string::npos ||
               upper_line.find("WARN") != std::string::npos ||
               upper_line.find("WARNING") != std::string::npos ||
               upper_line.find("WARNUNG") != std::string::npos) {
        entry.level = LogEntry::Level::Warning;
    } else if (upper_line.find("[*]") != std::string::npos ||
               upper_line.find("[+]") != std::string::npos ||
               upper_line.find("INFO") != std::string::npos) {
        entry.level = LogEntry::Level::Info;
    } else if (upper_line.find("DEBUG") != std::string::npos ||
               upper_line.find("TRACE") != std::string::npos) {
        entry.level = LogEntry::Level::Debug;
    } else {
        entry.level = LogEntry::Level::Unknown;
    }

    entry.message = line;
    return entry;
}

/**
 * @brief Parst einen mehrzeiligen String und aggregiert Zähler und Fehlermeldungen.
 * @param log_content Zu analysierender Text.
 * @return Aggregierte LogSummary.
 */
LogSummary LogAnalyzer::analyze_string(const std::string& log_content) const {
    LogSummary summary;
    std::istringstream stream(log_content);
    std::string line;
    int line_number = 1;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            ++line_number;
            continue;
        }

        ++summary.total_lines;
        LogEntry entry = parse_line(line, line_number);

        switch (entry.level) {
            case LogEntry::Level::Error:
                ++summary.error_count;
                summary.issues.push_back(entry);
                break;
            case LogEntry::Level::Warning:
                ++summary.warning_count;
                summary.issues.push_back(entry);
                break;
            case LogEntry::Level::Info:
                ++summary.info_count;
                break;
            case LogEntry::Level::Debug:
                ++summary.debug_count;
                break;
            default:
                break;
        }
        ++line_number;
    }

    return summary;
}

/**
 * @brief Liest eine Protokolldatei ein und übergibt ihren Inhalt an analyze_string.
 * @param file_path Dateipfad zur Protokolldatei.
 * @return LogSummary mit dem Analyseergebnis.
 */
LogSummary LogAnalyzer::analyze_file(const std::filesystem::path& file_path) const {
    if (!std::filesystem::exists(file_path)) {
        return {};
    }

    std::ifstream file(file_path);
    if (!file.is_open()) {
        return {};
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    return analyze_string(buffer.str());
}

/**
 * @brief Erstellt einen übersichtlichen textuellen Analysebericht aus einer LogSummary.
 * @param summary Zusammenfassung mit Zählern und Problemen.
 * @param source_name Name der analysierten Log-Quelle.
 * @return Formatierter Bericht.
 */
std::string LogAnalyzer::generate_report(const LogSummary& summary, const std::string& source_name) const {
    std::ostringstream out;
    out << "==================================================\n";
    out << " LOG-ANALYSEBERICHT: " << source_name << "\n";
    out << "==================================================\n\n";

    out << "Gesamtzeilen:  " << summary.total_lines << "\n";
    out << "Fehler:        " << summary.error_count << "\n";
    out << "Warnungen:     " << summary.warning_count << "\n";
    out << "Infos:         " << summary.info_count << "\n";
    out << "Debug:         " << summary.debug_count << "\n\n";

    if (summary.issues.empty()) {
        out << "[✓] Keine Fehler oder Warnungen im Log gefunden.\n";
    } else {
        out << "--------------------------------------------------\n";
        out << " GEFUNDENE PROBLEME (" << summary.issues.size() << ")\n";
        out << "--------------------------------------------------\n";

        for (const auto& issue : summary.issues) {
            std::string tag = (issue.level == LogEntry::Level::Error) ? "[FEHLER]" : "[WARNUNG]";
            out << std::setw(8) << std::left << tag << " Zeile " << std::setw(5) << issue.line_number << ": "
                << issue.raw_line << "\n";
        }
    }
    out << "==================================================\n";
    return out.str();
}
