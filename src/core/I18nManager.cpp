/**
 * @file I18nManager.cpp
 * @brief Implementierung des Internationalisierungsmanagers via gettext.
 * @author Gerhard Dickmeis
 * @date 2026-04-03
 */

#include "core/I18n.h"
#include <libintl.h>
#include <clocale>
#include <cstdlib>
#include <filesystem>
#include <iostream>

#define TEXT_DOMAIN "ai_workstation"

// GNU gettext interner Zähler zur Cache-Invalidierung bei Laufzeit-Sprachwechseln
extern "C" int _nl_msg_cat_cntr;

namespace core {

static std::string s_currentLanguage = "auto";

std::string I18nManager::resolveLocaleDir() {
    // 1. Lokales Verzeichnis im aktuellen Ausführungspfad
    std::filesystem::path localDir = std::filesystem::current_path() / "locale";
    if (std::filesystem::exists(localDir)) {
        return localDir.string();
    }
    // 2. Relativ zum Ausführungsort (z.B. wenn aus bin/ gestartet: ../locale)
    std::filesystem::path parentLocalDir = std::filesystem::current_path() / ".." / "locale";
    if (std::filesystem::exists(parentLocalDir)) {
        return std::filesystem::canonical(parentLocalDir).string();
    }
    // 3. FHS Standard-Systempfade (RPM Deployment)
    if (std::filesystem::exists("/usr/share/locale")) {
        return "/usr/share/locale";
    }
    if (std::filesystem::exists("/usr/local/share/locale")) {
        return "/usr/local/share/locale";
    }
    return localDir.string();
}

void I18nManager::init(const std::string& languagePreference) {
    setLanguage(languagePreference);
}

void I18nManager::setLanguage(const std::string& langCode) {
    s_currentLanguage = langCode;

    if (!langCode.empty() && langCode != "auto") {
        // GNU gettext wertet LANGUAGE primär aus:
        setenv("LANGUAGE", langCode.c_str(), 1);

        // glibc setlocale benötigt zwingend ein valides System-Locale (z. B. en_US.UTF-8):
        std::string fullLocale = langCode;
        if (langCode == "en") {
            fullLocale = "en_US.UTF-8";
        } else if (langCode == "de") {
            fullLocale = "de_DE.UTF-8";
        }

        setenv("LC_ALL", fullLocale.c_str(), 1);
        setenv("LANG", fullLocale.c_str(), 1);
    }

    // System-Locale initialisieren (wichtig: darf nicht "C" sein, sonst ignoriert gettext LANGUAGE)
    if (setlocale(LC_ALL, "") == nullptr) {
        // Fallback falls en_US.UTF-8 nicht generiert ist: Versuche Standard-C.UTF-8
        setlocale(LC_ALL, "C.UTF-8");
    }

    // STRIKTE LEITPLANKE: Numerisches Format muss für Gleitkomma/INI-Kompatibilität "C" bleiben
    setlocale(LC_NUMERIC, "C");
    std::locale::global(std::locale::classic());

    std::string localeDir = resolveLocaleDir();
    bindtextdomain(TEXT_DOMAIN, localeDir.c_str());
    bind_textdomain_codeset(TEXT_DOMAIN, "UTF-8");
    textdomain(TEXT_DOMAIN);

    // Cache von gettext invalidieren, falls Sprache zur Laufzeit gewechselt wird
    ++_nl_msg_cat_cntr;
}

std::string I18nManager::getCurrentLanguage() {
    return s_currentLanguage;
}

} // namespace core
