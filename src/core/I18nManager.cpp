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

namespace core {

static std::string s_currentLanguage = "auto";

std::string I18nManager::resolveLocaleDir() {
    // 1. Lokales Verzeichnis im aktuellen Ausführungspfad oder relativ zur Anwendung
    std::filesystem::path localDir = std::filesystem::current_path() / "locale";
    if (std::filesystem::exists(localDir)) {
        return localDir.string();
    }
    std::filesystem::path localDirRel = "locale";
    if (std::filesystem::exists(localDirRel)) {
        return std::filesystem::absolute(localDirRel).string();
    }
    // 2. FHS Standard-Systempfade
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
        setenv("LANGUAGE", langCode.c_str(), 1);
        setenv("LC_ALL", langCode.c_str(), 1);
        setenv("LANG", langCode.c_str(), 1);
    }

    setlocale(LC_ALL, "");

    // STRIKTE LEITPLANKE: Numerisches Format muss für Gleitkomma/INI-Kompatibilität "C" bleiben
    setlocale(LC_NUMERIC, "C");
    std::locale::global(std::locale::classic());

    std::string localeDir = resolveLocaleDir();
    bindtextdomain(TEXT_DOMAIN, localeDir.c_str());
    bind_textdomain_codeset(TEXT_DOMAIN, "UTF-8");
    textdomain(TEXT_DOMAIN);
}

std::string I18nManager::getCurrentLanguage() {
    return s_currentLanguage;
}

} // namespace core
