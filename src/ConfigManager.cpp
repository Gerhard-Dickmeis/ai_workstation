/**
 * @file config_manager.cpp
 * @brief Implementierung der Klasse ConfigManager zur Verwaltung von Konfigurationspfaden.
 * @author Gerhard
 *
 * ================================================================================
 * LIZENZ- UND HAFTUNGSAUSSCHLUSS-VEREINBARUNG
 * ================================================================================
 *
 * Dieses Projekt ist freie Open-Source-Software, lizenziert unter den Bedingungen 
 * der MIT-Lizenz (siehe unten).
 *
 * WICHTIGER HINWEIS ZUM HAFTUNGSAUSSCHLUSS (DEUTSCH):
 * --------------------------------------------------------------------------------
 * Die Bereitstellung dieser Software erfolgt unentgeltlich und "wie besehen" 
 * (AS IS). Der Autor bzw. die Urheberrechtsinhaber übernehmen keinerlei 
 * Gewährleistung oder Garantie für die Richtigkeit, Funktionsfähigkeit, 
 * Sicherheit oder Vollständigkeit der Software. 
 *
 * Die Nutzung dieser Software erfolgt auf eigenes Risiko des Anwenders. Jegliche 
 * Haftung des Autors für direkte, indirekte, zufällige, besondere oder Folgeschäden 
 * (einschließlich, aber nicht beschränkt auf Datenverlust, Betriebsunterbrechung, 
 * Systemausfälle oder finanzielle Verluste), die aus der Installation, Nutzung 
 * oder Unfähigkeit zur Nutzung dieser Software entstehen, ist im größtmöglichen 
 * gesetzlich zulässigen Umfang vollständig ausgeschlossen.
 *
 * ================================================================================
 * MIT LICENSE (CANONICAL TEXT)
 * ================================================================================
 *
 * Copyright (c) 2026 Gerhard
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "ConfigManager.hpp"
#include <cstdlib>
#include <exception>

#define CONFIG_MANAGER_DEFAULT_FILE "projekt.ini"
/**
 * @brief Liefert den Pfad zum Konfigurationsordner der Anwendung.
 * @return Verzeichnispfad unter ~/.config/ai_workstation/.
 */
std::filesystem::path ConfigManager::getConfigDir() {
    const char* home = std::getenv("HOME");
    std::filesystem::path dir;
    if (home) {
        dir = home;
    } else {
        dir = "."; // Fallback, falls HOME nicht gesetzt ist
    }
    dir /= ".config";
    dir /= "ai_workstation";
    return dir;
}

/**
 * @brief Stellt sicher, dass das Konfigurationsverzeichnis auf dem Dateisystem existiert.
 * @return true bei Erfolg, false bei Dateisystemausnahmen.
 */
bool ConfigManager::initializeConfigDir() {
    try {
        auto dir = getConfigDir();
        if (!std::filesystem::exists(dir)) {
            std::filesystem::create_directories(dir);
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

/**
 * @brief Ermittelt den vollständigen Pfad zur Standard-Konfigurationsdatei "projekt.ini".
 * @return Vollständiger Pfad zur Standard-Konfigurationsdatei.
 */
std::filesystem::path ConfigManager::getConfigFile() {
    return getConfigFile(CONFIG_MANAGER_DEFAULT_FILE);
}

/**
 * @brief Kombiniert das Konfigurationsverzeichnis mit dem übergebenen Dateinamen.
 * @param filename Name der Konfigurationsdatei.
 * @return Vollständiger Dateipfad.
 */
std::filesystem::path ConfigManager::getConfigFile(const std::string& filename) {
    return getConfigDir() / filename;
}