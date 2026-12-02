/**
 * @file RoleManager.h
 * @brief Deklaration der Klasse RoleManager zur Verwaltung und Bereitstellung von Rollen-Konfigurationsdateien.
 * @author Gerhard Dickmeis
 * @date 2026-03-30
 *
 * ================================================================================
 * LIZENZ- UND HAFTUNGSAUSSCHLUSS-VEREINBARUNG
 * ================================================================================
 *
 * Dieses Projekt ist freie Open-Source-Software, lizenziert unter den Bedingungen 
 * der MIT-Lizenz.
 *
 * WICHTIGER HINWEIS ZUM HAFTUNGSAUSSCHLUSS:
 * Die Bereitstellung dieser Software erfolgt unentgeltlich und "wie besehen" (AS IS).
 * Der Autor übernimmt keinerlei Gewährleistung oder Garantie für Richtigkeit,
 * Funktionsfähigkeit oder Vollständigkeit. Die Nutzung erfolgt auf eigenes Risiko.
 *
 * ================================================================================
 */

#pragma once

#include <string>
#include <filesystem>

namespace core {

/**
 * @enum RoleType
 * @brief Typisierte Auflistung aller unterstützten Agenten- und Systemrollen.
 */
enum class RoleType {
    Builder,        ///< Rolle für Kompilierung und Build-Überwachung
    Chat,           ///< Rolle für interaktiven KI-Dialog
    Developer,      ///< Rolle für C++17 Softwareentwicklung und Implementierung
    DocGenerator,   ///< Rolle für technische Dokumentation
    Manager,        ///< Rolle für Architektur und Anforderungsanalyse
    Task,           ///< Rolle für inkrementelle Code-Modifikationen
    Tester          ///< Rolle für QA-, Build- und Sicherheitsprüfungen
};

/**
 * @class RoleManager
 * @brief Verwaltet die Rollen-Konfigurationsdateien unter ~/.config/ai_workstation/roles/.
 *
 * Stellt sicher, dass das Rollen-Verzeichnis und alle Standarddateien bei Bedarf
 * mit vordefinierten Standardinhalten erzeugt werden und liefert die Dateiinhalte
 * als String getrennt nach Rollen zurück.
 */
class RoleManager {
public:
    /**
     * @brief Konstruktor der RoleManager-Klasse.
     * Initialisiert Verzeichnisse und erzeugt fehlende Rollen-Dateien mit Default-Inhalten.
     */
    RoleManager();

    /**
     * @brief Standard-Destruktor.
     */
    ~RoleManager() = default;

    /**
     * @brief Stellt sicher, dass das Rollen-Verzeichnis und alle Rollen-Dateien existieren.
     */
    void initializeRoles();

    /**
     * @brief Liefert den Inhalt einer Rollendatei anhand des RoleType Enums.
     * @param role Die abzufragende Rolle.
     * @return Inhalt der Rollendatei als std::string.
     */
    std::string getRoleContent(RoleType role) const;

    /**
     * @brief Liefert den Inhalt einer Rollendatei anhand des Rollennamens (z. B. "Builder", "Developer").
     * @param roleName Name der Rolle ohne Präfix und Dateiendung.
     * @return Inhalt der Rollendatei als std::string.
     */
    std::string getRoleContent(const std::string& roleName) const;

    /**
     * @brief Liefert den Inhalt von role_Builder.conf.
     * @return Rollen-Prompt des Builders als std::string.
     */
    std::string getBuilderContent() const;

    /**
     * @brief Liefert den Inhalt von role_Chat.conf.
     * @return Rollen-Prompt des Chats als std::string.
     */
    std::string getChatContent() const;

    /**
     * @brief Liefert den Inhalt von role_Developer.conf.
     * @return Rollen-Prompt des Entwicklers als std::string.
     */
    std::string getDeveloperContent() const;

    /**
     * @brief Liefert den Inhalt von role_DocGenerator.conf.
     * @return Rollen-Prompt des Dokumentationsgenerators als std::string.
     */
    std::string getDocGeneratorContent() const;

    /**
     * @brief Liefert den Inhalt von role_Manager.conf.
     * @return Rollen-Prompt des Managers / Architekten als std::string.
     */
    std::string getManagerContent() const;

    /**
     * @brief Liefert den Inhalt von role_Task.conf.
     * @return Rollen-Prompt des Task-Executors als std::string.
     */
    std::string getTaskContent() const;

    /**
     * @brief Liefert den Inhalt von role_Tester.conf.
     * @return Rollen-Prompt des Testers als std::string.
     */
    std::string getTesterContent() const;

    /**
     * @brief Ermittelt das Verzeichnis der Rollendateien (~/.config/ai_workstation/roles/).
     * @return Absoluter Pfad zum Rollenverzeichnis.
     */
    std::filesystem::path getRolesDirectory() const;

    /**
     * @brief Ermittelt den absoluten Dateipfad einer Rollendatei.
     * @param roleName Name der Rolle (z. B. "Builder").
     * @return Vollständiger Pfad zur Datei role_<roleName>.conf.
     */
    std::filesystem::path getRoleFilePath(const std::string& roleName) const;

private:
    /**
     * @brief Erstellt eine Rollendatei mit Standardinhalt, falls sie noch nicht existiert.
     * @param roleName Name der Rolle.
     * @param defaultContent Zu schreibender Standardinhalt.
     */
    void ensureRoleFileExists(const std::string& roleName, const std::string& defaultContent) const;

    /**
     * @brief Liest eine Textdatei vollständig ein.
     * @param filePath Pfad zur Datei.
     * @return Dateiinhalt als std::string.
     */
    std::string readTextFile(const std::filesystem::path& filePath) const;

    /**
     * @brief Wandelt einen RoleType in den zugehörigen Bezeichner um.
     * @param role Rolle.
     * @return String-Repräsentation der Rolle.
     */
    static std::string roleTypeToString(RoleType role);

    std::filesystem::path m_RolesDirectory; ///< Pfad zum Verzeichnis ~/.config/ai_workstation/roles/
};

} // namespace core