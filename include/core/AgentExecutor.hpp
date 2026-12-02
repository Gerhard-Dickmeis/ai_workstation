/**
 * @file AgentExecutor.hpp
 * @brief Deklaration der Klasse AgentExecutor zur Ausführung von KI-Agenten und Task-Orchestrierung.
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
 
 
#ifndef AGENT_EXECUTOR_HPP
#define AGENT_EXECUTOR_HPP

#include <string>
#include <filesystem>
#include <map>
#include "IniConfig.hpp"
#include "GeminiClient.hpp"
#include "core/RoleManager.h"

/**
 * @struct AgentResult
 * @brief Ergebnisstruktur eines Agenten-Durchlaufs.
 */
struct AgentResult {
    bool success = false;
    std::string rawResponse; ///< Unveränderte Rohtext-Antwort des Sprachmodells
};

/**
 * @struct BuildResult
 * @brief Ergebnisstruktur eines Kompilier- und Build-Durchlaufs inklusive Ausgaben.
 */
struct BuildResult {
    bool success = false;    ///< True, falls der Build fehlerfrei beendet wurde (Exit-Code 0)
    int exitCode = -1;       ///< Prozess-Rückgabewert
    std::string output;      ///< Kombinierte Standard- und Fehlerausgabe (stdout + stderr)
};

/**
 * @class AgentExecutor
 * @brief Kapselt die Ausführung von Prompts, XML-Code-Extraktion, Backups und automatische Rollbacks.
 */
class AgentExecutor {
public:
    /**
     * @brief Konstruktor für den AgentExecutor.
     * @param projectDir Wurzelverzeichnis des Zielprojekts.
     * @param config Zentrale INI-Konfiguration.
     * @param useLlama Flag zur Nutzung eines lokalen Llama/Ollama-Endpunkts.
     * @param llamaEndpoint Basis-URL des lokalen LLM-Servers.
     */
    explicit AgentExecutor(const std::string& projectDir, const IniConfig& config,
                           bool useLlama = false,
                           const std::string& llamaEndpoint = "http://localhost:11434/v1");

    /**
     * @brief Führt einen Agenten mit einer zugewiesenen Rolle aus.
     * @param roleKey Bezeichner der Rolle (z. B. "Manager", "Developer", "Tester").
     * @param taskOrInput Eingabeaufforderung bzw. Aufgabeninhalt.
     * @param logFileName Dateiname zum Abspeichern des Ergebnisses im logs/-Ordner.
     * @return AgentResult mit Erfolgsstatus und Rohantwort.
     */
    AgentResult runAgent(const std::string& roleKey, const std::string& taskOrInput, const std::string& logFileName = "");

    /**
     * @brief Parst XML-Dateiblöcke aus der Antwort und schreibt die Quellcodedateien auf die Festplatte.
     * @param response Antwortstring des Modells.
     * @return true, wenn mindestens eine Datei erfolgreich gespeichert wurde.
     */
    bool extractAndSaveXmlFiles(const std::string& response);

    /**
     * @brief Erzeugt einen zusammenhängenden HTML/Word-Dokumentationsbericht über das Projekt inklusive Code-Kontext.
     * @param projectRoot Wurzelverzeichnis des Zielprojekts.
     * @param existingCode Optionaler oder übergebener Quellcode-Kontext des Projekts.
     * @return true bei erfolgreicher Erstellung des Dokuments.
     */
    bool generateFinalReport(const std::filesystem::path& projectRoot, const std::string& existingCode = "");

    // Task-Orchestrierung & Zeitmaschinen-Schnittstelle

    /**
     * @brief Führt einen gesicherten Aufgabenzyklus mit automatischem Rollback bei Build-Fehlern aus.
     * @param taskText Beschreibung der Aufgabe.
     * @param buildCommand Zu prüfender Build-Befehl (z. B. "make").
     * @return true bei erfolgreichem Build, false bei Rollback.
     */
    bool executeSafeTaskCycle(const std::string& taskText, const std::string& buildCommand);

    /**
     * @brief Erzeugt vor Dateiänderungen ein Backup-Verzeichnis mit aktuellem Zeitstempel.
     * @return Zeitstempel-Identifikator des erstellten Checkpoints.
     */
    std::string createBackupBeforeChange() const;

    /**
     * @brief Erzeugt eine durch den Benutzer ausgelöste Baseline des aktuellen Quellcodes als Rollback-Segment.
     * @param baselineName Vom Benutzer vergebener Baselinename.
     * @return Name/Schlüssel des erstellten Rollback-Segments (z. B. YYYYMMDD_HHMMSS_Baselinename).
     */
    std::string createBaseline(const std::string& baselineName) const;

    /**
     * @brief Validiert den Build nach einer Änderung und rollt bei Fehlern optional auf den Checkpoint zurück.
     * @param timestamp Zeitstempel des Backups.
     * @param taskDescription Kurzbeschreibung der Aufgabe.
     * @param buildCommand Shell-Befehl zum Testen des Builds.
     * @param capturedOutput Optionaler Zeiger auf einen String, in den der Compiler-Output abgelegt wird.
     * @param autoRollback Gibt an, ob bei einem Build-Fehler automatisch ein Rollback ausgeführt werden soll (Standard: true).
     * @return true bei Build-Erfolg, sonst false.
     */
    bool finalizeOrRollback(const std::string& timestamp, const std::string& taskDescription,
                            const std::string& buildCommand, std::string* capturedOutput = nullptr,
                            bool autoRollback = true) const;

    /**
     * @brief Stellt Verzeichnisse (src, include) aus einem Checkpoint-Backup wieder her.
     * @param timestamp Checkpoint-Identifikator.
     */
    void rollback(const std::string& timestamp) const;

    /**
     * @brief Führt einen Kompilierungs- oder Test-Befehl über die Shell aus.
     * @param buildCommand Auszuführender Shell-Befehl (z. B. "make test").
     * @return true Wenn der Rückgabewert des Prozesses 0 war.
     * @return false Bei einem von 0 verschiedenen Rückgabewert (Build-Fehler).
     */
    bool runBuild(const std::string& buildCommand) const;

    /**
     * @brief Führt einen Build-Befehl aus und fängt stdout sowie stderr vollständig ab.
     * @param buildCommand Auszuführender Build-Befehl.
     * @return BuildResult Struktur mit Erfolg, Exit-Code und Ausgabetext.
     */
    BuildResult executeBuildWithCapture(const std::string& buildCommand) const;

private:
    std::string projectDir_;
    const IniConfig& config_;
    GeminiClient client_;
    core::RoleManager roleManager_;

    /**
     * @brief Sammelt alle bestehenden Quellcode- und Header-Dateien des Projekts ein.
     * @param projectRoot Wurzelverzeichnis des Zielprojekts.
     * @return Formatierter String aller Quellcodedateien mit Trennern.
     */
    std::string collectExistingCode(const std::filesystem::path& projectRoot) const;

    /**
     * @brief Speichert Text in eine Datei innerhalb des logs/-Ordners.
     * @param logFileName Name der Logdatei.
     * @param content Zu schreibender Text.
     */
    void saveLog(const std::string& logFileName, const std::string& content);

    /**
     * @brief Schreibt eine Projektdatei unter Erstellung nötiger Ordner.
     * @param relativePath Relativer Pfad im Projekt.
     * @param content Inhalt der Datei.
     */
    void saveProjectFile(const std::string& relativePath, const std::string& content);

    /**
     * @brief Sucht im Dokumentationsverzeichnis nach der neuesten Datei mit exaktem Namen oder Stamm.
     * @param docsDir Pfad zu docs/.
     * @param prefix Dateiname oder Stamm-Bezeichner des Artefakts.
     * @return Dateiinhalt als String.
     */
    std::string findLatestArtifact(const std::filesystem::path& docsDir, const std::string& prefix) const;

    /**
     * @brief Wandelt grundlegendes Markdown in HTML für Dokumentationsdateien um.
     * @param md Quelltext in Markdown.
     * @return Formatierter HTML-String.
     */
    std::string markdownToHtml(const std::string& md) const;

    /**
     * @brief Ersetzt Platzhalter der Form [variablenname] im Prompt-Template.
     * @param tmpl Rohes Template.
     * @param variables Map mit Ersetzungswerten.
     * @return Ausgefüllter Prompt-String.
     */
    std::string formatPrompt(std::string tmpl, const std::map<std::string, std::string>& variables) const;

    /**
     * @brief Lädt den Rollen-Prompt aus dem RoleManager.
     * @param roleKey Identifikator der Rolle.
     * @param defaultPrompt Fallback-Prompt.
     * @return Geladener Prompt.
     */
    std::string loadRolePrompt(const std::string& roleKey, const std::string& defaultPrompt);

    /**
     * @brief Erzeugt einen Zeitstempel im Format YYYYMMDD_HHMMSS.
     * @return Zeitstempel-String.
     */
    std::string getCurrentTimestamp() const;

    /**
     * @brief Sichert die Verzeichnisse src/ und include/ unter .orchestrator/bck/<timestamp>.
     * @param timestamp Name des Checkpoints.
     */
    void createBackup(const std::string& timestamp) const;

    /**
     * @brief Protokolliert eine gelöste Anforderung in orchestrator/requirements.txt.
     * @param timestamp Zeitstempel des Abschlusses.
     * @param taskDescription Beschreibung des erledigten Tasks.
     */
    void appendRequirement(const std::string& timestamp, const std::string& taskDescription) const;
};

namespace core {
    using AgentExecutor = ::AgentExecutor;
    using AgentResult = ::AgentResult;
    using BuildResult = ::BuildResult;
}

#endif // AGENT_EXECUTOR_HPP
