/**
 * @file main.cpp
 * @brief Haupteinstiegspunkt der AI Engineering Workstation Anwendung.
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

#include "gui/MainWindow.hpp"
#include "ConfigManager.hpp"
#include "IniConfig.hpp"
#include "core/I18n.h"
#include <gtkmm.h>
#include <filesystem>
#include <iostream>
#include <clocale>

/**
 * @brief Hauptfunktion der Anwendung.
 * Initialisiert die Locale, stellt das Konfigurationsverzeichnis sicher und startet die GTKmm-Applikation.
 * @param argc Anzahl der übergebenen Kommandozeilenargumente.
 * @param argv Array der Argumentstrings.
 * @return Exit-Code der Anwendung.
 */
int main(int argc, char* argv[]) {
    // 1. XDG-konformes Konfigurationsverzeichnis sicherstellen (~/.config/ai_workstation)
    if (ConfigManager::initializeConfigDir()) {
        std::cout << "[*] Config-Verzeichnis bereit: " << ConfigManager::getConfigDir() << std::endl;
    } else {
        std::cerr << "[!] Warnung: Konnte das Konfigurationsverzeichnis nicht erstellen!" << std::endl;
    }

    // 2. Konfigurationsdatei ermitteln: projekt.ini im Projektverzeichnis bevorzugen, sonst XDG-Pfad
    std::filesystem::path configPath = "projekt.ini";
    if (!std::filesystem::exists(configPath)) {
        configPath = ConfigManager::getConfigFile();
    }

    IniConfig config;
    if (std::filesystem::exists(configPath)) {
        config.load(configPath.string());
        std::cout << "[*] Konfiguration geladen: " << configPath.string() << std::endl;
    }

    std::string lang = config.get("General", "Language", "auto");
    std::cout << "[*] Aktive Spracheinstellung: " << lang << std::endl;

    // 3. Internationalisierung (i18n) vor Erstellung der GUI-Widgets initialisieren
    core::I18nManager::init(lang);

    // 4. GTK-Applikation starten
    auto app = Gtk::Application::create("org.ai.workstation");

    // Absicherung: GTK initialisiert intern Locales neu – LC_NUMERIC zwingend auf "C" halten
    std::setlocale(LC_NUMERIC, "C");

    return app->make_window_and_run<MainWindow>(argc, argv);
}
