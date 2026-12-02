/**
 * @file ConfigManager.hpp
 * @brief Deklaration der Klasse ConfigManager zur Ermittlung und Initialisierung von Konfigurationspfaden.
 * @author Gerhard
 */

#pragma once

#include <string>
#include <filesystem>

/**
 * @class ConfigManager
 * @brief Stellt Hilfsmethoden für XDG-konforme Anwendungs-Konfigurationsordner bereit.
 */
class ConfigManager {
public:
    /**
     * @brief Liefert den absoluten Pfad zum Benutzerkonfigurationsverzeichnis (~/.config/ai_workstation/).
     * @return Absoluter Verzeichnispfad als std::filesystem::path.
     */
    static std::filesystem::path getConfigDir();

    /**
     * @brief Erstellt das Konfigurationsverzeichnis rekursiv, falls es noch nicht existiert.
     * @return true bei Erfolg oder wenn das Verzeichnis bereits existiert, sonst false.
     */
    static bool initializeConfigDir();

    /**
     * @brief Ermittelt den vollständigen Pfad zur Standard-Konfigurationsdatei ("projekt.ini").
     * @return Vollständiger Pfad zur Standard-Konfigurationsdatei.
     */
    static std::filesystem::path getConfigFile();

    /**
     * @brief Ermittelt den vollständigen Pfad zu einer benannten INI-Datei im Konfigurationsordner.
     * @param filename Dateiname (z. B. "projekt.ini").
     * @return Vollständiger Pfad zur Konfigurationsdatei.
     */
    static std::filesystem::path getConfigFile(const std::string& filename);
};