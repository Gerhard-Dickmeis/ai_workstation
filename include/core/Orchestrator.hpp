/**
 * @file Orchestrator.hpp
 * @brief Deklaration der Orchestrator-Klasse zur Steuerung der KI-Agenten-Pipelines mit ExperienceStore-Anbindung.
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
#include <vector>
#include <filesystem>
#include "IniConfig.hpp"
#include "AgentExecutor.hpp"
#include "core/FileExtractor.hpp"
#include "core/OrchestratorLock.hpp"
#include "core/ExperienceStore.hpp"

/**
 * @enum AgentRole
 * @brief Definierte Rollen und Arbeitsmodi für den KI-Orchestrator.
 */
enum class AgentRole {
    Manager,       ///< Architektur- und Anforderungsanalyse (Architekt)
    Developer,     ///< Quellcode-Erstellung und Implementierung
    Builder,       ///< Kompilierung und Build-Validierung
    Tester,        ///< Qualitätssicherung, Security- und Audit-Prüfung
    DocGenerator,  ///< Generierung der technischen Projektdokumentation
    Loop,          ///< Vollautomatisierter Iterations- und Reparaturzyklus
    Task           ///< Inkrementelle und zielgerichtete Einzelaufgabe
};

/**
 * @enum LoopState
 * @brief Zustandsautomat des autonomen „Data“-Loops.
 */
enum class LoopState {
    Idle,        ///< Kein Loop aktiv
    Planning,    ///< Manager-Etappenplanung läuft
    Executing,   ///< Entwickler setzt Etappe um
    Verifying,   ///< Kompilierung & Test
    Evaluating,  ///< Selbsteinschätzung & Kreisdreh-Prüfung
    RedFlag,     ///< Rote Fahne: Data stoppt und wartet auf Rücksprache
    Reflecting,  ///< Nachbereitung und Leitplanken-Lernen
    Completed    ///< Alle Etappen erfolgreich abgeschlossen
};

/**
 * @struct RedFlagReport
 * @brief 4-Punkte-Lagebericht bei Auslösung des „Rote Fahne“-Protokolls.
 */
struct RedFlagReport {
    bool active = false;
    int stepId = 0;
    std::string stepTitle;
    int attemptCount = 0;
    std::string triggerReason;
    std::string compilerOutput;
    std::string currentPosition;    ///< 1. Wo stehen wir?
    std::string problemDescription; ///< 2. Was ist das Problem?
    std::string stopReason;         ///< 3. Warum stoppe ich?
    std::vector<std::string> options; ///< 4. Optionen zur Auswahl
    std::string backupTimestamp;
};

/**
 * @class Orchestrator
 * @brief Hauptsteuerungskomponente für KI-Agenten-Pipelines und Autonomie-Loops.
 */
class Orchestrator {
public:
    Orchestrator();
    ~Orchestrator() = default;

    static void printHelp(const char* programName);
    int runFromCli(int argc, char* argv[]);

    std::vector<TaskStep> runManager(const std::string& taskOrFile);
    void runDeveloper();
    bool runBuilder(int retryCount = 0);
    void runTester();
    void runDocGenerator();
    void runAutonomyLoop();
    void runSafeTask(const std::string& taskDescription);

    LoopState getLoopState() const { return loopState_; }
    void setLoopState(LoopState state) { loopState_ = state; }

    static std::filesystem::path getRedFlagFile(const std::string& projectDir);
    static std::filesystem::path getRedFlagResolutionFile(const std::string& projectDir);
    static bool hasActiveRedFlag(const std::string& projectDir);
    static RedFlagReport loadRedFlagReport(const std::string& projectDir);
    static void saveRedFlagReport(const std::string& projectDir, const RedFlagReport& report);
    static void clearRedFlag(const std::string& projectDir);
    static void saveResolution(const std::string& projectDir, int option, const std::string& userHint = "");

    void triggerRedFlag(const TaskStep& step, int attempts, const std::string& triggerReason,
                        const std::string& compilerOutput, const std::string& backupTimestamp);

    void setProjectDir(const std::string& dir) {
        projectDir_ = dir;
        expStore_.setProjectDir(dir);
    }

    void setUseLlama(bool useLlama, const std::string& endpoint = "http://localhost:11434/v1") {
        useLlama_ = useLlama;
        llamaEndpoint_ = endpoint;
    }

    ExperienceStore& getExperienceStore() { return expStore_; }

private:
    std::string readFile(const std::string& filepath) const;
    std::string collectExistingCode(const std::string& projectDir) const;
    void runReflectingPhase(const std::string& domain, const TaskStep& step, int attempts);
    std::string getArtifactGuidelinesPrompt() const;

    std::string projectDir_;
    bool useLlama_ = false;
    std::string llamaEndpoint_{"http://localhost:11434/v1"};
    IniConfig config_;
    std::filesystem::path configPath_;
    LoopState loopState_{LoopState::Idle};
    ExperienceStore expStore_;
};