/**
 * @file WorkflowController.cpp
 * @brief Implementierung des WorkflowControllers zur Steuerung von externen Prozessen und internen Orchestrator-Threads.
 */

#include "core/WorkflowController.hpp"
#include "core/Orchestrator.hpp"
#include "ConfigManager.hpp"
#include "IniConfig.hpp"
#include <glibmm/i18n.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <thread>
#include <filesystem>
#include <vector>
#include <algorithm>

namespace core {

namespace {

/**
 * @brief Maskiert ein Argument für die sichere Ausführung in einer POSIX-Shell.
 * 
 * Schließt die Zeichenkette in einfache Anführungszeichen ein und maskiert vorhandene
 * einfache Anführungszeichen.
 * 
 * @param str Die zu maskierende Zeichenkette.
 * @return std::string Das für Shell-Befehle sicher maskierte Argument.
 */
std::string escapeShellArg(const std::string& str) {
    std::string result = "'";
    for (char c : str) {
        if (c == '\'') {
            result += "'\\''";
        } else {
            result += c;
        }
    }
    result += "'";
    return result;
}

} // namespace

/**
 * @brief Konstruktor für den WorkflowController.
 * 
 * @param project_mgr Referenz auf den ProjectManager zur Pfad- und Variablenauflösung.
 * @param log_cb Callback-Funktion zur Ausgabe von Protokollmeldungen.
 * @param status_cb Callback-Funktion zur Aktualisierung des Ausführungsstatus.
 */
WorkflowController::WorkflowController(ProjectManager& project_mgr,
                                       LogCallback log_cb,
                                       StatusCallback status_cb)
    : m_ProjectMgr(project_mgr),
      m_LogCallback(std::move(log_cb)),
      m_StatusCallback(std::move(status_cb)) {}

/**
 * @brief Destruktor des WorkflowControllers.
 * 
 * Stoppt asynchron laufende Orchestrator-Instanzen und bereinigt Lock-Dateien.
 */
WorkflowController::~WorkflowController() {
    stopOrchestratorAsync();
}

/**
 * @brief Gibt eine Nachricht über das registrierte Log-Callback aus.
 * 
 * @param msg Die zu protokollierende Nachricht.
 */
void WorkflowController::log(const std::string& msg) {
    if (m_LogCallback) {
        m_LogCallback(msg);
    }
}

/**
 * @brief Informiert Abonnenten über eine Änderung des Orchestrator-Status.
 * 
 * @param running True, wenn der Orchestrator aktiv ist, andernfalls False.
 */
void WorkflowController::notifyStatus(bool running) {
    if (m_StatusCallback) {
        m_StatusCallback(running);
    }
}

/**
 * @brief Prüft, ob der Orchestrator derzeit läuft (intern oder extern).
 * 
 * @return true Der Orchestrator ist aktiv.
 * @return false Der Orchestrator ist inaktiv.
 */
bool WorkflowController::isRunning() const {
    bool isInternalRunning = OrchestratorLock::isRunning();
    bool isExternalRunning = (m_OrchestratorProcess && !m_OrchestratorProcess->get_identifier().empty());
    return isInternalRunning || isExternalRunning;
}

/**
 * @brief Schaltet den Orchestrator um (startet ihn bei Inaktivität, stoppt ihn bei Aktivität).
 */
void WorkflowController::toggleOrchestrator() {
    if (isRunning()) {
        stopOrchestratorAsync();
    } else {
        startOrchestratorAsync();
    }
}

/**
 * @brief Startet den Orchestrator asynchron (entweder als interner Thread oder externer Prozess).
 * 
 * Liest die Konfiguration aus projekt.ini aus und entscheidet anhand der Option
 * `UseInternalOrchestrator`, ob der Orchestrator in einem separaten C++-Thread
 * oder als Gio::Subprocess ausgeführt wird.
 */
void WorkflowController::startOrchestratorAsync() {
    auto iniPath = ConfigManager::getConfigFile();
    IniConfig config;
    config.load(iniPath.string());

    std::string rawCmd = config.get("Commands", "OrchestratorBin", "./ai_orchestrator");
    std::string resolvedCmd = m_ProjectMgr.resolveCommandVariables(rawCmd);
    bool useInternal = config.get("Commands", "UseInternalOrchestrator", "true") == "true";

    if (useInternal) {
        log(std::string(_("[*] Starte Orchestrator intern (C++ Thread): ")) + resolvedCmd + "\n");
        size_t redirPos = resolvedCmd.find('>');
        std::string cmdPart = resolvedCmd;
        std::string redirectFile = "";

        if (redirPos != std::string::npos) {
            cmdPart = resolvedCmd.substr(0, redirPos);
            redirectFile = resolvedCmd.substr(redirPos + 1);
            redirectFile.erase(0, redirectFile.find_first_not_of(" \t"));
            redirectFile.erase(redirectFile.find_last_not_of(" \t") + 1);
        }

        std::vector<std::string> tokens;
        std::istringstream iss(cmdPart);
        std::string token;
        while (iss >> token) {
            tokens.push_back(token);
        }

        if (tokens.empty()) {
            log(_("[!] Fehler: Leeres Orchestrator-Kommando.\n"));
            notifyStatus(false);
            return;
        }

        if (tokens.size() == 1) {
            tokens.push_back("task");
            tokens.push_back("--workspace");
            tokens.push_back(m_ProjectMgr.getCurrentProjectPath());
            tokens.push_back("-req");
            tokens.push_back(m_ProjectMgr.getRequirementsPath());
        }

        notifyStatus(true);

        std::thread([this, tokens, redirectFile]() {
            std::ofstream fileStream;
            std::streambuf* oldCout = std::cout.rdbuf();
            std::streambuf* oldCerr = std::cerr.rdbuf();

            if (!redirectFile.empty()) {
                fileStream.open(redirectFile, std::ios::app);
                if (fileStream.is_open()) {
                    std::cout.rdbuf(fileStream.rdbuf());
                    std::cerr.rdbuf(fileStream.rdbuf());
                }
            }

            try {
                std::vector<char*> argv;
                for (const auto& s : tokens) {
                    argv.push_back(const_cast<char*>(s.c_str()));
                }
                Orchestrator orchestrator;
                orchestrator.runFromCli(static_cast<int>(argv.size()), argv.data());

                Glib::signal_idle().connect([this]() {
                    log(_("[*] Interner Orchestrator-Durchlauf beendet.\n"));
                    notifyStatus(false);
                    return false;
                });
            } catch (const std::exception& e) {
                std::string err = e.what();
                Glib::signal_idle().connect([this, err]() {
                    log(std::string(_("[!] Ausnahme im internen Orchestrator: ")) + err + "\n");
                    notifyStatus(false);
                    return false;
                });
            }

            if (!redirectFile.empty()) {
                std::cout.rdbuf(oldCout);
                std::cerr.rdbuf(oldCerr);
            }
        }).detach();
    } else {
        log(_("[*] Starte Orchestrator-Hintergrundprozess (extern)...\n"));
        try {
            std::vector<std::string> args = {"sh", "-c", resolvedCmd};
            m_OrchestratorProcess = Gio::Subprocess::create(args);
            log(std::string(_("[*] Orchestrator gestartet: ")) + resolvedCmd + "\n");
            notifyStatus(true);
        } catch (const Glib::Error& err) {
            log(std::string(_("[!] Fehler beim Starten des Orchestrators: ")) + std::string(err.what()) + "\n");
            notifyStatus(false);
        }
    }
}

/**
 * @brief Hält den laufenden Orchestrator an und bereinigt die Ressourcen.
 * 
 * Beendet den externen Subprozess (sofern aktiv) und entfernt die Lock-Datei.
 */
void WorkflowController::stopOrchestratorAsync() {
    if (m_OrchestratorProcess) {
        log(_("[*] Stoppe externen Orchestrator-Prozess...\n"));
        m_OrchestratorProcess->force_exit();
        m_OrchestratorProcess.reset();
    }
    auto lockPath = ConfigManager::getConfigDir() / "orchestrator.lock";
    if (std::filesystem::exists(lockPath)) {
        log(_("[*] Räume internes Orchestrator-Lock auf...\n"));
        std::error_code ec;
        std::filesystem::remove(lockPath, ec);
    }
    notifyStatus(false);
    log(_("[*] Orchestrator angehalten.\n"));
}

void WorkflowController::resumeOrchestratorAsync(int option, const std::string& hint) {
    std::string projectPath = m_ProjectMgr.getCurrentProjectPath();
    Orchestrator::saveResolution(projectPath, option, hint);
    log(std::string(_("[*] Rote-Fahne-Vorgabe gespeichert (Option ")) + std::to_string(option) + _("). Setze Autonomie-Loop fort...\n"));
    auto iniPath = ConfigManager::getConfigFile();
    IniConfig config;
    config.load(iniPath.string());        
    runWorkflowAgent("Loop", config.get("Commands", "WorkflowLoop", "./ai_orchestrator loop"));
}

/**
 * @brief Führt einen Workflow-Agenten für eine bestimmte Rolle aus.
 * 
 * Unterstützt Rollen wie Architect, Developer, Tester, Documenter und Loop.
 * Je nach Konfiguration wird die Rolle intern in einem separaten Thread oder
 * extern über die Shell gestartet.
 * 
 * @param roleKey Der Bezeichner der Rolle (z. B. "Architect", "Developer").
 * @param defaultCmd Standardbefehl, falls kein spezifischer Befehl in der Konfiguration hinterlegt ist.
 */
void WorkflowController::runWorkflowAgent(const std::string& roleKey, const std::string& defaultCmd) {
    IniConfig config;
    auto iniPath = ConfigManager::getConfigFile();
    config.load(iniPath.string());

    std::string configKey = (roleKey == "Loop") ? "WorkflowLoop" : ("Workflow" + roleKey);
    std::string rawCmd = config.get("Commands", configKey, defaultCmd);
    std::string resolvedCmd = m_ProjectMgr.resolveCommandVariables(rawCmd);

    bool useInternal = config.get("Commands", "UseInternalOrchestrator", "true") == "true";

    if (useInternal) {
        log(std::string(_("[*] Starte Orchestrator-Rolle [")) + roleKey + _("] intern: ") + resolvedCmd + "\n");

        // 1. Config-String in Tokens zerlegen
        std::vector<std::string> tokens;
        std::istringstream iss(resolvedCmd);
        std::string token;
        while (iss >> token) {
            tokens.push_back(token);
        }

        // 2. Fallback-Kommando ermitteln
        std::string cliCommand = "task";
        if (roleKey == "Architect") cliCommand = "manager";
        else if (roleKey == "Developer") cliCommand = "developer";
        else if (roleKey == "Tester") cliCommand = "tester";
        else if (roleKey == "Documenter") cliCommand = "doc";
        else if (roleKey == "Loop") cliCommand = "loop";

        // Falls im Config-String nur das Binary ohne Unterbefehl stand:
        if (tokens.size() == 1) {
            tokens.push_back(cliCommand);
        }

        // 3. Ergänze Workspace und Requirements, falls in tokens noch nicht vorhanden
        auto hasArg = [&tokens](const std::string& arg) {
            return std::find(tokens.begin(), tokens.end(), arg) != tokens.end();
        };

        if (!hasArg("--workspace")) {
            tokens.push_back("--workspace");
            tokens.push_back(m_ProjectMgr.getCurrentProjectPath());
        }
        if (!hasArg("-req")) {
            tokens.push_back("-req");
            tokens.push_back(m_ProjectMgr.getRequirementsPath());
        }

        notifyStatus(true);

        std::thread([this, tokens]() {
            try {
                std::vector<char*> argv;
                for (const auto& s : tokens) {
                    argv.push_back(const_cast<char*>(s.c_str()));
                }
                Orchestrator orchestrator;
                orchestrator.runFromCli(static_cast<int>(argv.size()), argv.data());

                Glib::signal_idle().connect([this]() {
                    log(_("[*] Interner Rollen-Durchlauf beendet.\n"));
                    notifyStatus(false);
                    return false;
                });
            } catch (const std::exception& e) {
                std::string err = e.what();
                Glib::signal_idle().connect([this, err]() {
                    log(std::string(_("[!] Ausnahme im internen Orchestrator: ")) + err + "\n");
                    notifyStatus(false);
                    return false;
                });
            }
        }).detach();
    } else {
        log(std::string(_("[*] Triggere externen Workflow [")) + roleKey + ":" + resolvedCmd + "]\n");
        std::string fullCmd = resolvedCmd + " &";
        std::system(fullCmd.c_str());
    }
}

/**
 * @brief Führt einen Konsolenbefehl in einem neuen Terminalfenster aus.
 * 
 * Erkennt automatisch installierte Terminal-Emulatoren (Ptyxis, GNOME Terminal,
 * Konsole, Alacritty, xterm) und startet den Befehl im Hintergrund.
 * 
 * @param cmd Der auszuführende Shell-Befehl.
 */
void WorkflowController::runInTerminal(const std::string& cmd) {
    std::string closePrompt = _("Drücke Enter zum Schließen...");
    std::string fullCmd = (cmd.empty() || cmd == "bash")
                              ? "bash"
                              : (cmd + "; echo; echo '" + closePrompt + "'; read");

    std::string terminalBinary = "";
    std::string terminalArgs = "";

    if (!Glib::find_program_in_path("ptyxis").empty()) {
        terminalBinary = "ptyxis";
        terminalArgs = "-- bash -c ";
    } else if (!Glib::find_program_in_path("gnome-terminal").empty()) {
        terminalBinary = "gnome-terminal";
        terminalArgs = "-- bash -c ";
    } else if (!Glib::find_program_in_path("konsole").empty()) {
        terminalBinary = "konsole";
        terminalArgs = "-e bash -c ";
    } else if (!Glib::find_program_in_path("alacritty").empty()) {
        terminalBinary = "alacritty";
        terminalArgs = "-e bash -c ";
    } else {
        terminalBinary = "xterm";
        terminalArgs = "-e ";
    }

    std::string finalCmd = terminalBinary + " " + terminalArgs + escapeShellArg(fullCmd) + " &";
    std::system(finalCmd.c_str());
}

/**
 * @brief Öffnet ein interaktives Bash-Terminal.
 */
void WorkflowController::runShell() {
    log(_("[*] Öffne externes Terminal (Shell)...\n"));
    runInTerminal("bash");
}

/**
 * @brief Führt den konfigurierten 'make clean'-Befehl in einem Terminalfenster aus.
 */
void WorkflowController::runMakeClean() {
    log(_("[*] Starte 'make clean'...\n"));
    IniConfig config;
    config.load(ConfigManager::getConfigFile().string());
    std::string cmd = config.get("Commands", "ToolMakeClean", "make clean");
    runInTerminal(cmd);
}

/**
 * @brief Führt den konfigurierten 'make'-Befehl in einem Terminalfenster aus.
 */
void WorkflowController::runMake() {
    log(_("[*] Starte 'make'...\n"));
    IniConfig config;
    config.load(ConfigManager::getConfigFile().string());
    std::string cmd = config.get("Commands", "ToolMake", "make");
    runInTerminal(cmd);
}

/**
 * @brief Führt den konfigurierten 'make dbg'-Befehl in einem Terminalfenster aus.
 */
void WorkflowController::runMakeDbg() {
    log(_("[*] Starte 'make dbg'...\n"));
    IniConfig config;
    config.load(ConfigManager::getConfigFile().string());
    std::string cmd = config.get("Commands", "ToolMakeDbg", "make dbg");
    runInTerminal(cmd);
}

/**
 * @brief Startet die Anwendung über den konfigurierten Ausführungsbefehl in einem Terminalfenster.
 */
void WorkflowController::runRun() {
    log(_("[*] Starte Anwendung (run)...\n"));
    IniConfig config;
    config.load(ConfigManager::getConfigFile().string());
    std::string cmd = config.get("Commands", "ToolRun", "make run");
    runInTerminal(cmd);
}

/**
 * @brief Startet die Anwendung im Debug-Modus über den konfigurierten Befehl in einem Terminalfenster.
 */
void WorkflowController::runRunDbg() {
    log(_("[*] Starte Anwendung im Debugger (run dbg)...\n"));
    IniConfig config;
    config.load(ConfigManager::getConfigFile().string());
    std::string cmd = config.get("Commands", "ToolRunDbg", "make run-dbg");
    runInTerminal(cmd);
}

} // namespace core
