
/**
 * @file IniConfig_impl.h
 * @brief Template-Implementierungen für IniConfig-Methoden.
 * @author Gerhard
 */

#ifndef INICONFIG_IMPL_H
#define INICONFIG_IMPL_H

#include <sstream>
#include <algorithm>

/**
 * @brief Liest einen String-Parameter aus einer Sektion.
 * @param section Name der Sektion.
 * @param key Schlüsselbezeichner.
 * @param defaultValue Standardwert, falls Schlüssel nicht existiert.
 * @return Gefundener Wert oder defaultValue.
 */
inline std::string IniConfig::get(const std::string& section, const std::string& key, const std::string& defaultValue) const {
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
T IniConfig::get(const std::string& section, const std::string& key, const T& defaultValue) const {
    auto secIt = std::find_if(sections_.begin(), sections_.end(), [&section](const Section& s) {
        return s.name == section;
    });

    if (secIt != sections_.end()) {
        for (const auto& el : secIt->elements) {
            if (el.type == Element::KEY_VALUE && el.key == key) {
                std::stringstream ss(el.value);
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
void IniConfig::set(const std::string& section, const std::string& key, const T& value) {
    std::stringstream ss;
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

    for (auto& el : targetSec->elements) {
        if (el.type == Element::KEY_VALUE && el.key == key) {
            el.value = ss.str();
            return;
        }
    }
    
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
bool IniConfig::getParameter(const std::string& section, const std::string& key, T& value) const {
    auto secIt = std::find_if(sections_.begin(), sections_.end(), [&section](const Section& s) {
        return s.name == section;
    });

    if (secIt != sections_.end()) {
        for (const auto& el : secIt->elements) {
            if (el.type == Element::KEY_VALUE && el.key == key) {
                std::stringstream ss(el.value);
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
void IniConfig::setParameter(const std::string& section, const std::string& key, const T& value) {
    set(section, key, value);
}

#endif // INICONFIG_IMPL_H
