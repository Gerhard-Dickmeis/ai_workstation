/**
 * @file I18n.h
 * @brief Internationalisierungs- und Lokalisierungsunterstützung via GNU gettext und GLib.
 * @author Gerhard Dickmeis
 * @date 2026-04-03
 */

#pragma once

#include <glib/gi18n.h>
#include <string>

namespace core {

/**
 * @class I18nManager
 * @brief Kapselt gettext-Initialisierung, Textdomain-Registrierung und dynamischen Sprachwechsel.
 */
class I18nManager {
public:
    I18nManager() = delete;

    /**
     * @brief Initialisiert das gettext-Subsystem mit der konfigurierten Sprache.
     * @param languagePreference Sprachcode (z. B. "de", "en" oder "auto").
     */
    static void init(const std::string& languagePreference = "auto");

    /**
     * @brief Wechselt die aktive Anzeigesprache zur Laufzeit.
     * @param langCode Sprachkürzel ("de", "en", "auto").
     */
    static void setLanguage(const std::string& langCode);

    /**
     * @brief Liefert den aktuell gesetzten Sprachcode zurück.
     * @return Gesetzter Sprachcode.
     */
    static std::string getCurrentLanguage();

    /**
     * @brief Ermittelt den relativen oder absoluten Pfad zum Übersetzungsverzeichnis (locale/).
     * @return Pfad zum Locale-Verzeichnis.
     */
    static std::string resolveLocaleDir();
};

} // namespace core
