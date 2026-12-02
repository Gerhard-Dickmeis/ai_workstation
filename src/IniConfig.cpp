
/**
 * @file IniConfig.cpp
 * @brief Implementierung der Lade- und Speicherlogik für IniConfig.
 * @author Gerhard
 */

#include "IniConfig.h"
#include <fstream>
#include <sstream>
#include <algorithm>

/**
 * @brief Entfernt führende und nachfolgende Leerraumzeichen (Whitespace) aus einem String.
 * @param str Ursprünglicher String.
 * @return Getrimmter String.
 */
std::string IniConfig::trim(const std::string& str) const {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, (last - first + 1));
}

/**
 * @brief Lädt die angegebene INI-Datei und parst Abschnitte und Schlüsselwerte.
 * @param filename Pfad zur zu ladenden Datei.
 * @return true bei erfolgreichem Öffnen und Parsen, sonst false.
 */
bool IniConfig::load(const std::string& filename) {
    std::ifstream file(filename);
    if (!file.is_open()) {
        return false;
    }
    filename_ = filename;
    sections_.clear();
    currentSection_ = "global";
    std::string line;
    std::string accumulatedLine = "";

    while (std::getline(file, line)) {
        // Zeilenenden bereinigen (\r für Windows-Dateien)
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::string trimmed = trim(line);

        // Prüfen, ob die Zeile mit einem Backslash endet (Fortsetzungszeile für Multi-Line Werte)
        if (!trimmed.empty() && trimmed.back() == '\\') {
            trimmed.pop_back(); // Backslash entfernen
            accumulatedLine += trim(trimmed) + "\n"; // Zeile akkumulieren
            continue;
        } else if (!accumulatedLine.empty()) {
            accumulatedLine += trimmed;
            line = accumulatedLine;
            accumulatedLine = "";
            trimmed = trim(line);
        }

        // Sicherstellen, dass die aktuelle Sektion im Vektor existiert
        auto getOrCreateSection = [this](const std::string& secName) -> Section* {
            auto it = std::find_if(sections_.begin(), sections_.end(), [&secName](const Section& s) {
                return s.name == secName;
            });
            if (it != sections_.end()) {
                return &(*it);
            }
            sections_.push_back({secName, {}});
            return &sections_.back();
        };

        Section* targetSec = getOrCreateSection(currentSection_);

        // Sektion erkennen [SectionName]
        if (!trimmed.empty() && trimmed.front() == '[' && trimmed.back() == ']') {
            currentSection_ = trim(trimmed.substr(1, trimmed.length() - 2));
            targetSec = getOrCreateSection(currentSection_);
            continue;
        }

        // Leere Zeilen erhalten
        if (trimmed.empty()) {
            Element el;
            el.type = Element::EMPTY;
            el.rawLine = "";
            targetSec->elements.push_back(el);
            continue;
        }

        // Kommentare (# oder ;) erhalten
        if (trimmed[0] == ';' || trimmed[0] == '#') {
            Element el;
            el.type = Element::COMMENT;
            el.rawLine = line; // Originalzeile inklusive Einrückung/Kommentartext behalten
            targetSec->elements.push_back(el);
            continue;
        }

        // Key-Value erkennen
        size_t eqPos = trimmed.find('=');
        if (eqPos != std::string::npos) {
            std::string key = trim(trimmed.substr(0, eqPos));
            std::string value = trim(trimmed.substr(eqPos + 1));

            // Prüfen, ob der Key in dieser Sektion schon existiert -> aktualisieren
            bool updated = false;
            for (auto& el : targetSec->elements) {
                if (el.type == Element::KEY_VALUE && el.key == key) {
                    el.value = value;
                    el.rawLine = line;
                    updated = true;
                    break;
                }
            }

            if (!updated) {
                Element el;
                el.type = Element::KEY_VALUE;
                el.rawLine = line;
                el.key = key;
                el.value = value;
                targetSec->elements.push_back(el);
            }
        }
    }
    return true;
}

/**
 * @brief Schreibt die aktuellen Konfigurationsabschnitte in eine INI-Datei.
 * @param filename Zieldateipfad (optional).
 * @return true bei erfolgreichem Schreibvorgang, sonst false.
 */
bool IniConfig::save(const std::string& filename) {
    std::string target = filename.empty() ? filename_ : filename;
    std::ofstream file(target);
    if (!file.is_open()) return false;

    for (size_t i = 0; i < sections_.size(); ++i) {
        const auto& sec = sections_[i];
        
        if (sec.name != "global") {
            file << "[" << sec.name << "]\n";
        }

        for (const auto& el : sec.elements) {
            if (el.type == Element::COMMENT) file << el.rawLine << "\n";
            else if (el.type == Element::KEY_VALUE) file << el.key << " = " << el.value << "\n";
            else if (el.type == Element::EMPTY) file << "\n";
        }
    }
    return true;
}
