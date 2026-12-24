/**
 * @file ProjectManager.cpp
 * @brief Implementierung der ProjectManager-Klasse zur Verwaltung von Projekten,
 *        deren Verzeichnisstruktur und Pfadvariablen.
 */

#include "core/ProjectManager.hpp"
#include "ConfigManager.hpp"
#include "IniConfig.hpp"
#include <filesystem>
#include <fstream>
#include <libintl.h>
#include <sstream>

#ifndef _
#define _(String) gettext(String)
#endif

namespace core {

/**
 * @brief Konstruktor für ProjectManager.
 * @param log_callback Callback-Funktion zur Ausgabe von Protokollmeldungen.
 */
ProjectManager::ProjectManager(LogCallback log_callback)
    : m_LogCallback(std::move(log_callback)) {}

/**
 * @brief Gibt eine Protokollnachricht über den registrierten Callback aus.
 * @param msg Die auszugebende Nachricht.
 */
void ProjectManager::log(const std::string& msg) {
    if (m_LogCallback) {
        m_LogCallback(msg);
    }
}

/**
 * @brief Initialisiert das Standardprojekt anhand der INI-Konfiguration oder des aktuellen Arbeitsverzeichnisses.
 * 
 * Liest den Pfad des letzten Projekts aus der Konfiguration (`projekt.ini`). Existiert dieser Pfad
 * und ist ein gültiges Verzeichnis, wird dorthin gewechselt. Andernfalls wird das aktuelle
 * Arbeitsverzeichnis übernommen.
 * 
 * @return Der absolute oder relative Pfad zum aktuell gesetzten Projektverzeichnis als std::string.
 */
std::string ProjectManager::initializeDefaultProject() {
    auto iniPath = ConfigManager::getConfigFile();
    IniConfig config;
    config.load(iniPath.string());

    std::string lastProject = config.get("Project", "LastPath", std::string(""));
    if (!lastProject.empty() && std::filesystem::exists(lastProject) && std::filesystem::is_directory(lastProject)) {
        try {
            std::filesystem::current_path(lastProject);
            m_CurrentProjectPath = lastProject;
        } catch (...) {
            m_CurrentProjectPath = std::filesystem::current_path().string();
        }
    } else {
        m_CurrentProjectPath = std::filesystem::current_path().string();
    }

    return m_CurrentProjectPath;
}

/**
 * @brief Wechselt das aktive Projektverzeichnis und persistiert die Auswahl in der Konfiguration.
 * 
 * Setzt das aktuelle Arbeitsverzeichnis auf `project_path`, aktualisiert den Eintrag `LastPath`
 * in der Konfigurationsdatei `projekt.ini` und stellt sicher, dass die grundlegende Verzeichnisstruktur
 * vorhanden ist.
 * 
 * @param project_path Der Pfad zum Ziel-Projektverzeichnis.
 * @return true bei erfolgreichem Wechsel, false bei Auftreten eines Fehlers (z. B. Dateisystemausnahme).
 */
bool ProjectManager::switchProject(const std::string& project_path) {
    try {
        std::filesystem::current_path(project_path);
        m_CurrentProjectPath = project_path;

        auto iniPath = ConfigManager::getConfigFile();
        IniConfig cfg;
        cfg.load(iniPath.string());
        cfg.set("Project", "LastPath", project_path);
        cfg.save(iniPath.string());

        initProjectStructure();
        log(std::string(_("[*] Zu Projekt gewechselt: ")) + project_path + "\n");
        return true;
    } catch (const std::exception& e) {
        log(std::string(_("[!] Fehler beim Projektwechsel: ")) + e.what() + "\n");
        return false;
    }
}

/**
 * @brief Erstellt die grundlegende Projektstruktur (z. B. 'docs/', 'requirements.txt', 'newtask.txt'), falls noch nicht vorhanden.
 * 
 * Kopiert bei Bedarf Templates aus dem Konfigurationsverzeichnis und ersetzt Platzhalter wie `{project_name}`.
 */
void ProjectManager::initProjectStructure() {
    std::filesystem::path docsDir = std::filesystem::path(m_CurrentProjectPath) / "docs";
    if (!std::filesystem::exists(docsDir)) {
        std::filesystem::create_directory(docsDir);
        log(_("[*] Ordner 'docs/' erfolgreich erstellt.\n"));
    }

    std::filesystem::path reqPath = getRequirementsPath();
    if (!std::filesystem::exists(reqPath)) {
        auto configDir = ConfigManager::getConfigDir();
        auto templatePath = configDir / "requirements_template.txt";
        if (std::filesystem::exists(templatePath)) {
            std::filesystem::create_directories(reqPath.parent_path());
            std::filesystem::copy_file(templatePath, reqPath);
            std::ifstream inFile(reqPath);
            std::string content((std::istreambuf_iterator<char>(inFile)), std::istreambuf_iterator<char>());
            inFile.close();

            std::string projName = std::filesystem::path(m_CurrentProjectPath).filename().string();
            size_t pos = content.find("{project_name}");
            if (pos != std::string::npos) {
                content.replace(pos, 14, projName);
            }
            std::ofstream outFile(reqPath);
            outFile << content;
            outFile.close();

            log(std::string(_("[*] Standard-Anforderungsdatei aus Template erstellt: ")) + reqPath.string() + "\n");
        }
    }

    std::filesystem::path taskPath = docsDir / "newtask.txt";
    if (!std::filesystem::exists(taskPath)) {
        std::ofstream tFile(taskPath);
        tFile << "# Aktuelle Task / Arbeitsanweisung für Agenten\n\n";
        tFile << "Beschreibe hier die konkrete Teilaufgabe für den nächsten Agenten-Durchlauf.\n";
        tFile.close();
        log(_("[*] Standard-Datei 'docs/newtask.txt' erstellt.\n"));
    }
}

/**
 * @brief Ersetzt vordefinierte Platzhalter in einem Befehlsstring durch tatsächliche Pfade.
 * 
 * Unterstützte Variablen:
 * - `{project_path}`: Aktueller Projektpfad
 * - `{requirements}`: Pfad zur in der Konfiguration definierten Anforderungsdatei (Standard: `docs/requirements.txt`)
 * - `{task}`: Pfad zur in der Konfiguration definierten Task-Datei (Standard: `docs/newtask.txt`)
 * 
 * @param raw_cmd Der ursprüngliche Befehlsstring mit Platzhaltern.
 * @return Der Befehlsstring mit aufgelösten Pfadvariablen.
 */
std::string ProjectManager::resolveCommandVariables(const std::string& raw_cmd) const {
    std::string cmd = raw_cmd;
    std::string project_path = m_CurrentProjectPath.empty() ? std::filesystem::current_path().string() : m_CurrentProjectPath;

    IniConfig config;
    auto iniPath = ConfigManager::getConfigFile();
    config.load(iniPath.string());
    std::string reqRel = config.get("Commands", "ArtRequirements", "docs/requirements.txt");
    std::string req_path = (std::filesystem::path(project_path) / reqRel).string();
    std::string taskRel = config.get("Commands", "ArtTask", "docs/newtask.txt");
    std::string task_path = (std::filesystem::path(project_path) / taskRel).string();

    size_t pos = 0;
    while ((pos = cmd.find("{project_path}", pos)) != std::string::npos) {
        cmd.replace(pos, 14, project_path);
        pos += project_path.length();
    }

    pos = 0;
    while ((pos = cmd.find("{requirements}", pos)) != std::string::npos) {
        cmd.replace(pos, 14, req_path);
        pos += req_path.length();
    }

    pos = 0;
    while ((pos = cmd.find("{task}", pos)) != std::string::npos) {
        cmd.replace(pos, 6, task_path);
        pos += task_path.length();
    }

    return cmd;
}

/**
 * @brief Ruft den relativen oder absoluten Pfad eines Artefakts aus der INI-Konfiguration ab.
 * 
 * @param artKey Der Konfigurationsschlüssel in der Sektion `[Commands]`.
 * @param defaultRelPath Der Standardpfad, falls der Schlüssel nicht existiert.
 * @return Der konfigurierte Artefaktpfad oder der Standardpfad.
 */
std::string ProjectManager::getArtifactPath(const std::string& artKey, const std::string& defaultRelPath) const {
    auto iniPath = ConfigManager::getConfigFile();
    IniConfig config;
    config.load(iniPath.string());
    return config.get("Commands", artKey, defaultRelPath);
}

/**
 * @brief Liefert den absoluten Pfad zur `requirements.txt` des aktuellen Projekts.
 * 
 * @return Pfad zur konfigurierten Requirements-Datei im aktuellen Projekt.
 */
std::string ProjectManager::getRequirementsPath() const {
    auto iniPath = ConfigManager::getConfigFile();
    IniConfig config;
    config.load(iniPath.string());
    std::string reqRel = config.get("Commands", "ArtRequirements", "docs/requirements.txt");
    return (std::filesystem::path(m_CurrentProjectPath) / reqRel).string();
}

} // namespace core
