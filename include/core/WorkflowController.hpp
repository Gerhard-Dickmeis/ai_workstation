#pragma once

#include "core/ProjectManager.hpp"
#include <giomm/subprocess.h>
#include <glibmm.h>
#include <string>
#include <functional>
#include <memory>

/**
 * @file WorkflowController.hpp
 * @brief Deklaration des WorkflowControllers zur Steuerung externer Build-Tools und KI-Prozesse.
 */

namespace core {

/**
 * @brief Steuert Build-Werkzeuge, externe Terminals und den Lebenszyklus des KI-Orchestrators.
 *
 * Verwaltet asynchrone Subprozesse, führt Build-Befehle (Make, Debug-Runs) aus,
 * startet interaktive Terminals und orchestriert spezialisierte KI-Workflow-Agenten.
 */
class WorkflowController {
public:
    /**
     * @brief Callback-Signatur für Log-Nachrichten.
     * @param message Die zu protokollierende Nachricht.
     */
    using LogCallback = std::function<void(const std::string& message)>;

    /**
     * @brief Callback-Signatur für Statusänderungen des Orchestrators.
     * @param is_running Gibt an, ob der Orchestrator-Prozess aktuell aktiv ist.
     */
    using StatusCallback = std::function<void(bool is_running)>;

    /**
     * @brief Erstellt eine neue Instanz des WorkflowControllers.
     * @param project_mgr Referenz auf den Projektmanager für Pfad- und Konfigurationsinformationen.
     * @param log_cb Optionaler Callback für Log-Ausgaben.
     * @param status_cb Optionaler Callback für Statusänderungen des Orchestrators.
     */
    WorkflowController(ProjectManager& project_mgr,
                       LogCallback log_cb = nullptr,
                       StatusCallback status_cb = nullptr);

    /**
     * @brief Destruktor. Beendet ggf. noch laufende Prozesse sicher.
     */
    ~WorkflowController();

    // Orchestrator Steuerung

    /**
     * @brief Schaltet den Orchestrator um (startet ihn, falls inaktiv; stoppt ihn, falls aktiv).
     */
    void toggleOrchestrator();

    /**
     * @brief Startet den Orchestrator-Prozess asynchron im Hintergrund.
     */
    void startOrchestratorAsync();

    /**
     * @brief Beendet den laufenden Orchestrator-Prozess asynchron.
     */
    void stopOrchestratorAsync();

    /**
     * @brief Prüft, ob der Orchestrator-Prozess derzeit ausgeführt wird.
     * @return true, wenn der Orchestrator aktiv ist, andernfalls false.
     */
    bool isRunning() const;

    /**
     * @brief Nimmt einen nach einer Roten Fahne unterbrochenen Loop mit der gewählten Option wieder auf.
     * @param option 1 (Versuch mit Hinweis), 2 (Überspringen) oder 3 (Rollback).
     * @param hint Optionaler Benutzerhinweis.
     */
    void resumeOrchestratorAsync(int option, const std::string& hint = "");

    // Workflow Agenten (Loop, Manager, Dev, Tester, Doc)

    /**
     * @brief Startet einen spezifischen Workflow-Agenten in einem separaten Terminal.
     * @param roleKey Der Konfigurationsschlüssel der Agentenrolle (z. B. "dev", "tester").
     * @param defaultCmd Der Standard-Befehl, falls kein spezifischer konfiguriert ist.
     */
    void runWorkflowAgent(const std::string& roleKey, const std::string& defaultCmd);

    // Externe Build Tools & Terminal

    /**
     * @brief Führt einen beliebigen Shell-Befehl in einem neuen Terminalfenster aus.
     * @param cmd Der auszuführende Befehl.
     */
    void runInTerminal(const std::string& cmd);

    /**
     * @brief Öffnet eine interaktive Shell im aktuellen Projektverzeichnis.
     */
    void runShell();

    /**
     * @brief Führt das Build-Kommando `make clean` im Projektverzeichnis aus.
     */
    void runMakeClean();

    /**
     * @brief Führt das Standard-Build-Kommando `make` aus.
     */
    void runMake();

    /**
     * @brief Führt einen Debug-Build (z. B. `make debug`) aus.
     */
    void runMakeDbg();

    /**
     * @brief Führt das gebaute Projektziel normal aus.
     */
    void runRun();

    /**
     * @brief Führt das Projektziel in einem Debugger (z. B. GDB) aus.
     */
    void runRunDbg();

    /**
     * @brief Setzt oder aktualisiert den Callback für Log-Ausgaben.
     * @param cb Der aufzurufende Log-Callback.
     */
    void setLogCallback(LogCallback cb) { m_LogCallback = std::move(cb); }

    /**
     * @brief Setzt oder aktualisiert den Callback für Orchestrator-Statusänderungen.
     * @param cb Der aufzurufende Status-Callback.
     */
    void setStatusCallback(StatusCallback cb) { m_StatusCallback = std::move(cb); }

private:
    /**
     * @brief Gibt eine Nachricht über den registrierten LogCallback aus, falls vorhanden.
     * @param msg Die auszugebende Nachricht.
     */
    void log(const std::string& msg);

    /**
     * @brief Benachrichtigt Listener über eine Statusänderung des Orchestrators.
     * @param running Der aktuelle Laufzeitstatus.
     */
    void notifyStatus(bool running);

    ProjectManager& m_ProjectMgr;                         ///< Referenz auf den verwaltenden Projektmanager.
    LogCallback m_LogCallback;                             ///< Aktiver Log-Callback.
    StatusCallback m_StatusCallback;                       ///< Aktiver Status-Callback.
    Glib::RefPtr<Gio::Subprocess> m_OrchestratorProcess;  ///< Handle auf den asynchronen Orchestrator-Subprozess.
};

} // namespace core