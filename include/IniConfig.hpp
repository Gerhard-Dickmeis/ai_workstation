/**
 * @file IniConfig.hpp
 * @brief Deklaration und Inline-Implementierung der INI-Konfigurationsverwaltungsklasse IniConfig.
 * @author Gerhard
 */

#ifndef INICONFIG_HPP
#define INICONFIG_HPP

#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <algorithm>
#include <locale>

/**
 * @class IniConfig
 * @brief Parser und Serialisierer für INI-Konfigurationsdateien mit Unterstützung für Multi-Line Werte.
 */
class IniConfig {
public:
    /**
     * @struct Element
     * @brief Repräsentiert eine Zeile innerhalb einer INI-Sektion (Kommentar, Key-Value oder Leerzeile).
     */
    struct Element {
        enum Type { COMMENT, KEY_VALUE, EMPTY };
        Type type;                  ///< Elementtyp
        std::string rawLine;        ///< Ursprüngliche Zeile
        std::string key;            ///< Schlüsselname
        std::string value;          ///< Zugehöriger Wert
    };

    /**
     * @brief Standardkonstruktor.
     */
    IniConfig() = default;

    /**
     * @brief Lädt eine INI-Datei ein und parst deren Sektionen und Schlüssel.
     * @param filename Dateipfad zur INI-Datei.
     * @return true, falls die Datei erfolgreich geladen und geparst wurde.
     */
    bool load(const std::string& filename);

    /**
     * @brief Speichert die aktuelle Konfiguration in eine Datei.
     * @param filename Dateipfad. Bei Leerstring wird der Pfad aus load() wiederverwendet.
     * @return true bei erfolgreichem Speichern, sonst false.
     */
    bool save(const std::string& filename = "");

    /**
     * @brief Prüft, ob eine Sektion existiert und mindestens einen Key-Value-Eintrag enthält.
     * @param section Name der Sektion.
     * @return true, wenn die Sektion existiert und Einträge hat.
     */
    inline bool hasSection(const std::string& section) const {
        auto secIt = std::find_if(sections_.begin(), sections_.end(), [&section](const Section& s) {
            return s.name == section;
        });
        if (secIt != sections_.end()) {
            for (const auto& el : secIt->elements) {
                if (el.type == Element::KEY_VALUE) {
                    return true;
                }
            }
        }
        return false;
    }

    /**
     * @brief Liest einen String-Parameter aus einer Sektion.
     * @param section Name der Sektion.
     * @param key Schlüsselbezeichner.
     * @param defaultValue Standardwert, falls Schlüssel nicht existiert.
     * @return Gefundener Wert oder defaultValue.
     */
    inline std::string get(const std::string& section, const std::string& key, const std::string& defaultValue) const {
        auto secIt = std::find_if(sections_.begin(), sections_.end(), [&section](const Section& s) {
            return s.name == section;
        });

        if (secIt != sections_.end()) {
            for (const auto& el : secIt->elements) {
                if (el.type == Element::KEY_VALUE && el.key == key) {
                    return el.value;
                }
            }
        }
        return defaultValue;
    }

    /**
     * @brief Liest einen typisierten Wert (z. B. int, bool) aus einer Sektion.
     * @tparam T Zieltyp.
     * @param section Name der Sektion.
     * @param key Schlüsselbezeichner.
     * @param defaultValue Standardwert, falls Schlüssel nicht existiert.
     * @return Gefundener und konvertierter Wert oder defaultValue.
     */
    template <typename T>
    T get(const std::string& section, const std::string& key, const T& defaultValue) const {
        auto secIt = std::find_if(sections_.begin(), sections_.end(), [&section](const Section& s) {
            return s.name == section;
        });

        if (secIt != sections_.end()) {
            for (const auto& el : secIt->elements) {
                if (el.type == Element::KEY_VALUE && el.key == key) {
                    std::stringstream ss(el.value);
                    ss.imbue(std::locale::classic());
                    T val;
                    return (ss >> val) ? val : defaultValue;
                }
            }
        }
        return defaultValue;
    }

    /**
     * @brief Setzt oder aktualisiert einen Wert in einer Sektion.
     * @tparam T Werttyp.
     * @param section Name der Sektion.
     * @param key Schlüsselbezeichner.
     * @param value Zu speichernder Wert.
     */
    template <typename T>
    void set(const std::string& section, const std::string& key, const T& value) {
        std::stringstream ss;
        ss.imbue(std::locale::classic());
        ss << value;

        auto secIt = std::find_if(sections_.begin(), sections_.end(), [&section](const Section& s) {
            return s.name == section;
        });

        Section* targetSec = nullptr;
        if (secIt != sections_.end()) {
            targetSec = &(*secIt);
        } else {
            sections_.push_back({section, {}});
            targetSec = &sections_.back();
        }

        // Prüfen, ob der Key in dieser Sektion schon existiert -> aktualisieren
        for (auto& el : targetSec->elements) {
            if (el.type == Element::KEY_VALUE && el.key == key) {
                el.value = ss.str();
                return;
            }
        }

        // Wenn Key neu ist, hängen wir ihn sauber an die Sektion an
        Element newEl;
        newEl.type = Element::KEY_VALUE;
        newEl.rawLine = "";
        newEl.key = key;
        newEl.value = ss.str();

        targetSec->elements.push_back(newEl);
    }

    /**
     * @brief Liest einen Parameter in eine Referenzvariable.
     * @tparam T Werttyp.
     * @param section Sektionsname.
     * @param key Schlüsselbezeichner.
     * @param value Referenz, in die das Ergebnis geschrieben wird.
     * @return true, falls der Schlüssel existiert und konvertiert werden konnte.
     */
    template <typename T>
    bool getParameter(const std::string& section, const std::string& key, T& value) const {
        auto secIt = std::find_if(sections_.begin(), sections_.end(), [&section](const Section& s) {
            return s.name == section;
        });

        if (secIt != sections_.end()) {
            for (const auto& el : secIt->elements) {
                if (el.type == Element::KEY_VALUE && el.key == key) {
                    std::stringstream ss(el.value);
                    ss.imbue(std::locale::classic());
                    T val;
                    if (ss >> val) {
                        value = val;
                        return true;
                    }
                }
            }
        }
        return false;
    }

    /**
     * @brief Hilfsmethode zum Setzen eines Parameters (Alias für set).
     * @tparam T Werttyp.
     * @param section Sektionsname.
     * @param key Schlüsselname.
     * @param value Zu setzender Wert.
     */
    template <typename T>
    void setParameter(const std::string& section, const std::string& key, const T& value) {
        set(section, key, value);
    }

private:
    /**
     * @struct Section
     * @brief Repräsentiert eine INI-Sektion mit Namen und Liste ihrer Einträge.
     */
    struct Section {
        std::string name;
        std::vector<Element> elements;
    };

    std::vector<Section> sections_;
    std::string currentSection_ = "global";
    std::string filename_;

    /**
     * @brief Entfernt voran- und nachstehende Leerzeichen/Tabs/Zeilenumbrüche.
     * @param str Eingabe-String.
     * @return Bereinigter String.
     */
    std::string trim(const std::string& str) const;
};

// Spezialisierung für bool zur robusten Behandlung von true/false/1/0
template <>
inline bool IniConfig::get<bool>(const std::string& section, const std::string& key, const bool& defaultValue) const {
    std::string val = get(section, key, "");
    if (val.empty()) return defaultValue;
    std::string lower = trim(val);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return static_cast<char>(::tolower(c));
    });
    if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") return true;
    if (lower == "false" || lower == "0" || lower == "no" || lower == "off") return false;
    return defaultValue;
}

template <>
inline void IniConfig::set<bool>(const std::string& section, const std::string& key, const bool& value) {
    set(section, key, std::string(value ? "true" : "false"));
}

template <>
inline bool IniConfig::getParameter<bool>(const std::string& section, const std::string& key, bool& value) const {
    std::string val;
    if (getParameter(section, key, val)) {
        std::string lower = trim(val);
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
            return static_cast<char>(::tolower(c));
        });
        if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") {
            value = true;
            return true;
        }
        if (lower == "false" || lower == "0" || lower == "no" || lower == "off") {
            value = false;
            return true;
        }
    }
    return false;
}

#endif // INICONFIG_HPP
