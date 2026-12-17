/**
 * @file Orchestrator.cpp
 * @brief Implementierung der Orchestrator-Steuerungsklasse mit Etappenzerlegung, RedFlag-Protokoll,
 *        Erfahrungsgedächtnis und Reifegrad-Steuerung.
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

#include "core/Orchestrator.hpp"
#include "core/OrchestratorLock.hpp"
#include "core/FileExtractor.hpp"
#include "core/LogManager.h"
#include "ConfigManager.hpp"
#include <libintl.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <csignal>
#include <cstdio>
#include <algorithm>

#ifndef _
#define _(String) gettext(String)
#endif

namespace {

void signalHandler(int signum) {
    core::LogManager::getInstance().log(std::string(_("\n[Orchestrator Signal ")) + std::to_string(signum) + _("] Abgefangen. Räume Lock auf...\n"));
    if (OrchestratorLock::globalLock) {
        OrchestratorLock::globalLock->release();
    }
    std::exit(signum);
}

std::string trimString(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, last - first + 1);
}

} // namespace

Orchestrator::Orchestrator()
    : configPath_(ConfigManager::getConfigFile()) {

    if (!config_.load(configPath_.string())) {
        core::LogManager::getInstance().log(_("[!] Fehler: projekt.ini konnte nicht geladen werden!\n"));
        return;
    }
    projectDir_ = config_.get("Project", "ProjectPath", std::filesystem::current_path().string());
    llamaEndpoint_ = config_.get("Llama", "Endpoint", "http://localhost:11434/v1");
    expStore_.setProjectDir(projectDir_);
}

std::filesystem::path Orchestrator::getRedFlagFile(const std::string& projectDir) {
    return std::filesystem::path(projectDir) / ".orchestrator" / "red_flag_state.json";
}

std::filesystem::path Orchestrator::getRedFlagResolutionFile(const std::string& projectDir) {
    return std::filesystem::path(projectDir) / ".orchestrator" / "red_flag_resolution.json";
}

bool Orchestrator::hasActiveRedFlag(const std::string& projectDir) {
    auto file = getRedFlagFile(projectDir);
    if (!std::filesystem::exists(file)) return false;
    auto report = loadRedFlagReport(projectDir);
    return report.active;
}

RedFlagReport Orchestrator::loadRedFlagReport(const std::string& projectDir) {
    RedFlagReport report;
    std::filesystem::path filePath = getRedFlagFile(projectDir);
    if (!std::filesystem::exists(filePath)) return report;

    try {
        std::ifstream ifs(filePath);
        if (ifs.is_open()) {
            nlohmann::json j;
            ifs >> j;
            report.active = j.value("active", false);
            report.stepId = j.value("step_id", 0);
            report.stepTitle = j.value("step_title", "");
            report.attemptCount = j.value("attempt_count", 0);
            report.triggerReason = j.value("trigger_reason", "");
            report.compilerOutput = j.value("compiler_output", "");
            report.currentPosition = j.value("current_position", "");
            report.problemDescription = j.value("problem_description", "");
            report.stopReason = j.value("stop_reason", "");
            if (j.contains("options") && j["options"].is_array()) {
                report.options = j["options"].get<std::vector<std::string>>();
            }
            report.backupTimestamp = j.value("backup_timestamp", "");
        }
    } catch (...) {}
    return report;
}

void Orchestrator::saveRedFlagReport(const std::string& projectDir, const RedFlagReport& report) {
    std::filesystem::path dir = std::filesystem::path(projectDir) / ".orchestrator";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);

    nlohmann::json j;
    j["active"] = report.active;
    j["step_id"] = report.stepId;
    j["step_title"] = report.stepTitle;
    j["attempt_count"] = report.attemptCount;
    j["trigger_reason"] = report.triggerReason;
    j["compiler_output"] = report.compilerOutput;
    j["current_position"] = report.currentPosition;
    j["problem_description"] = report.problemDescription;
    j["stop_reason"] = report.stopReason;
    j["options"] = report.options;
    j["backup_timestamp"] = report.backupTimestamp;

    std::ofstream ofs(dir / "red_flag_state.json");
    if (ofs.is_open()) {
        ofs << j.dump(4);
    }
}

void Orchestrator::clearRedFlag(const std::string& projectDir) {
    std::error_code ec;
    std::filesystem::remove(getRedFlagFile(projectDir), ec);
    std::filesystem::remove(getRedFlagResolutionFile(projectDir), ec);
}

void Orchestrator::saveResolution(const std::string& projectDir, int option, const std::string& userHint) {
    std::filesystem::path dir = std::filesystem::path(projectDir) / ".orchestrator";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);

    nlohmann::json j;
    j["option"] = option;
    j["hint"] = userHint;

    std::ofstream ofs(dir / "red_flag_resolution.json");
    if (ofs.is_open()) {
        ofs << j.dump(4);
    }
}

void Orchestrator::triggerRedFlag(const TaskStep& step, int attempts, const std::string& triggerReason,
                                  const std::string& compilerOutput, const std::string& backupTimestamp) {
    std::string domain = expStore_.detectDomain(step.title + " " + step.description);
    expStore_.recordFailure(domain);

    RedFlagReport report;
    report.active = true;
    report.stepId = step.id;
    report.stepTitle = step.title;
    report.attemptCount = attempts;
    report.triggerReason = triggerReason;
    report.compilerOutput = compilerOutput;
    report.backupTimestamp = backupTimestamp;

    report.currentPosition = "Etappe " + std::to_string(step.id) + ": " + step.title + " [Domäne: " + domain + "]";
    
    std::string snippet = compilerOutput;
    if (snippet.size() > 600) {
        snippet = snippet.substr(0, 600) + "\n... [gekürzt]";
    }
    report.problemDescription = "Kompilierung/Build fehlgeschlagen oder Blocker erkannt.\n" +
                                (snippet.empty() ? "(Kein Compiler-Output)" : snippet);
    report.stopReason = triggerReason;
    report.options = {
        "[1] Weiterer Versuch mit individuellem Hinweis",
        "[2] Teilschritt überspringen und fortfahren",
        "[3] Rollback zum vorherigen Stand"
    };

    saveRedFlagReport(projectDir_, report);
    setLoopState(LoopState::RedFlag);

    core::LogManager::getInstance().log(std::string(_("\n🚩 [ROTE FAHNE AUSGELÖST]\n"
        "   1. Wo stehen wir:   ")) + report.currentPosition + _("\n"
        "   2. Was ist Problem: ") + report.stopReason + _("\n"
        "   3. Warum Stopp:     ") + triggerReason + _("\n"
        "   4. Optionen:        [1] Hinweis / [2] Überspringen / [3] Rollback\n"
        "   Zwischenstand gesichert in .orchestrator/red_flag_state.json.\n"));
}

void Orchestrator::runReflectingPhase(const std::string& domain, const TaskStep& step, int attempts) {
    setLoopState(LoopState::Reflecting);
    core::LogManager::getInstance().log(std::string(_("\n[Data-Reflexion] Nachlese für Domäne '")) + domain + _("' (Etappe ") + std::to_string(step.id) + _(")...\n"));

    std::string learnedRule = "";
    if (attempts > 0) {
        learnedRule = "Bei '" + step.title + "': Compiler-/Linker-Abhängigkeiten und Signaturen vorab genau synchronisieren.";
    }

    expStore_.recordSuccess(domain, learnedRule);
    auto exp = expStore_.getDomainExperience(domain);
    core::LogManager::getInstance().log(std::string(_("[Data-Reifegrad] Domäne: ")) + domain + _(" -> Reifegrad ") + std::to_string(exp.maturityLevel)
        + _(" (Erfolge: ") + std::to_string(exp.successCount) + _(", Fehlschläge: ") + std::to_string(exp.failureCount)
        + _(", Leitplanken: ") + std::to_string(exp.guardrails.size()) + _(")\n"));
}

std::string Orchestrator::readFile(const std::string& filepath) const {
    std::ifstream file(filepath);
    if (!file.is_open()) return "";
    std::string content;
    std::string line;
    while (std::getline(file, line)) {
        content += line;
        content += '\n';
    }
    return content;
}

std::string Orchestrator::collectExistingCode(const std::string& projectDir) const {
    std::string codeContext;
    std::filesystem::path srcPath = std::filesystem::path(projectDir) / "src";
    std::filesystem::path incPath = std::filesystem::path(projectDir) / "include";
    
    auto scanDir = [&](const std::filesystem::path& dir) {
        if (std::filesystem::exists(dir)) {
            for (auto const& entry : std::filesystem::recursive_directory_iterator(dir)) {
                if (entry.is_regular_file()) {
                    std::string relPath = std::filesystem::relative(entry.path(), projectDir).string();
                    codeContext += "=== DATEI: " + relPath + " ===\n";
                    codeContext += readFile(entry.path().string()) + "\n\n";
                }
            }
        }
    };
    scanDir(incPath);
    scanDir(srcPath);

    std::filesystem::path mfPath = std::filesystem::path(projectDir) / "Makefile";
    if (std::filesystem::exists(mfPath)) {
        codeContext += "=== DATEI: Makefile ===\n" + readFile(mfPath.string()) + "\n\n";
    } else {
        std::filesystem::path mfLower = std::filesystem::path(projectDir) / "makefile";
        if (std::filesystem::exists(mfLower)) {
            codeContext += "=== DATEI: makefile ===\n" + readFile(mfLower.string()) + "\n\n";
        }
    }

    return codeContext;
}

std::string Orchestrator::getArtifactGuidelinesPrompt() const {
    std::string reqPath = config_.get("Commands", "ArtRequirements", "docs/requirements.txt");
    std::string mgrPath = config_.get("Commands", "ArtManager", "docs/manager_concept.md");
    std::string devPath = config_.get("Commands", "ArtDeveloper", "docs/developer_concept.md");
    std::string testPath = config_.get("Commands", "ArtTest", "docs/test_concept.md");
    std::string docPath = config_.get("Commands", "ArtDoc", "docs/documentation.pdf");
    std::string taskPath = config_.get("Commands", "ArtTask", "docs/newtask.txt");

    return "=== VEREINBARTE ARTEFAKT-DATEIEN (KEINE PRÄFIXE VERWENDEN) ===\n"
           "- Anforderungsdatei:  " + reqPath + "\n"
           "- Architektenkonzept: " + mgrPath + "\n"
           "- Entwicklerkonzept:  " + devPath + "\n"
           "- Testkonzept:        " + testPath + "\n"
           "- Dokumentation:      " + docPath + "\n"
           "- Aufgabenstellung:   " + taskPath + "\n\n"
           "Erfinde keine neuen Anforderungsdateien oder nummerierte Präfixe (wie "
           "00_projekt_requirements.txt oder 01_...). Verwende ausschließlich die "
           "oben definierten Dateipfade!\n\n";
}

void Orchestrator::printHelp(const char* programName) {
    std::string help = std::string(_("=================================================================\n"
        "AI Engineering Workstation CLI Orchestrator\n"
        "Verwendung:\n")) +
        std::string(programName) + _(" [Befehl] [Task/Argument] [--workspace <pfad>] [-req <datei>] [--llama [url]] [--model <name>]\n\n"
        "Verfügbare Befehle:\n"
        "  manager [Task/Datei] Startet den Architekten\n"
        "  developer          Startet den C++17 Entwickler\n"
        "  builder            Führt 'clean && make' aus\n"
        "  tester             QA & Security-Audit\n"
        "  doc/docs           Generiert Projektdokumentation\n"
        "  loop               Startet autonomen Korrektur- und Testkreis\n"
        "  task [Beschreibung] Inkrementelle Task-Ausführung\n"
        "  resume [1|2|3] [hint] Fortsetzung nach Roter Fahne\n");
    core::LogManager::getInstance().log(help);
}

std::vector<TaskStep> Orchestrator::runManager(const std::string& taskOrFile) {
    setLoopState(LoopState::Planning);
    AgentExecutor executor(projectDir_, config_, useLlama_, llamaEndpoint_);
    
    std::string fileContent = readFile(taskOrFile);
    std::string foundPath = taskOrFile;
    if (fileContent.empty()) {
        std::string altPath = projectDir_ + "/" + taskOrFile;
        fileContent = readFile(altPath);
        if (!fileContent.empty()) {
            foundPath = altPath;
        } else {
            std::string docPath = projectDir_ + "/docs/" + taskOrFile;
            fileContent = readFile(docPath);
            if (!fileContent.empty()) foundPath = docPath;
        }
    }
    
    std::string task = taskOrFile;
    if (!fileContent.empty()) {
        core::LogManager::getInstance().log(std::string(_("[*] Lese Anforderungen aus Projektdatei: ")) + foundPath + "\n");
        task = "Erstelle ein Architekturkonzept basierend auf folgenden Anforderungen:\n\n" + fileContent;
    }

    std::string domain = expStore_.detectDomain(task);
    std::string guardrails = expStore_.getGuardrailsPrompt(domain);
    if (!guardrails.empty()) {
        task += "\n" + guardrails;
    }
    
    task = getArtifactGuidelinesPrompt() + task;

    std::string bckTimestamp = executor.createBackupBeforeChange();
    AgentResult result = executor.runAgent("Manager", task, "manager_concept.log");
    std::vector<TaskStep> steps;

    if (result.success) {
        std::string artManagerRel = config_.get("Commands", "ArtManager", "docs/manager_concept.md");
        std::filesystem::path targetPath = std::filesystem::path(projectDir_) / artManagerRel;
        std::error_code ec;
        std::filesystem::create_directories(targetPath.parent_path(), ec);

        std::ofstream ofs(targetPath);
        if (ofs.is_open()) {
            ofs << result.rawResponse;
            ofs.close();
            core::LogManager::getInstance().log(std::string(_("[*] Artefakt erfolgreich gespeichert: ")) + targetPath.string() + "\n");
        }

        steps = FileExtractor::extractPlan(result.rawResponse);
        core::LogManager::getInstance().log(std::string(_("[*] Manager-Etappenplan extrahiert: ")) + std::to_string(steps.size()) + _(" Einzelschritte identifiziert.\n"));
        for (const auto& s : steps) {
            core::LogManager::getInstance().log(std::string(_("    -> [Schritt ")) + std::to_string(s.id) + "] " + s.title + ": " + s.description + "\n");
        }

        executor.finalizeOrRollback(bckTimestamp, "Manager-Konzept erstellt: " + taskOrFile, "true");
    }
    setLoopState(LoopState::Idle);
    return steps;
}

void Orchestrator::runDeveloper() {
    setLoopState(LoopState::Executing);
    AgentExecutor executor(projectDir_, config_, useLlama_, llamaEndpoint_);
    std::string artManagerRel = config_.get("Commands", "ArtManager", "docs/manager_concept.md");
    std::filesystem::path conceptPath = std::filesystem::path(projectDir_) / artManagerRel;
    std::string conceptContent = readFile(conceptPath.string());
    if (conceptContent.empty()) {
        std::filesystem::path fallback1 = std::filesystem::path(projectDir_) / "docs/manager_concept.md";
        conceptContent = readFile(fallback1.string());
        if (conceptContent.empty()) {
            std::filesystem::path fallback2 = std::filesystem::path(projectDir_) / "docs/manager_concept.txt";
            conceptContent = readFile(fallback2.string());
        }
    }
    if (conceptContent.empty()) {
        core::LogManager::getInstance().log(std::string(_("[!] Fehler: Kein Manager-Konzept unter ")) + conceptPath.string() + _(" gefunden!\n"));
        setLoopState(LoopState::Idle);
        return;
    }

    std::string domain = expStore_.detectDomain(conceptContent);
    std::string guardrails = expStore_.getGuardrailsPrompt(domain);
    
    std::string devPrompt = getArtifactGuidelinesPrompt() +
                            "Basierend auf folgendem Architekturkonzept, setze die Dateien komplett um.\n"
                            "WICHTIG: Gib vor den Dateien den <meta> Block aus und jede Datei im XML-Format:\n"
                            "<file path=\"relativer/pfad/zu/datei.cpp\">\n<![CDATA[\n// Quellcode...\n]]></file>\n\n"
                            "=== KONZEPT ===\n" + conceptContent + "\n\n" +
                            guardrails + "\n\n" +
                            "=== BESTEHENDER CODE ===\n" + collectExistingCode(projectDir_);
    
    std::string bckTimestamp = executor.createBackupBeforeChange();
    AgentResult result = executor.runAgent("Developer", devPrompt, "developer_code.log");
    if (result.success) {
        ExecutionMetadata meta = FileExtractor::extractMetadata(result.rawResponse);
        core::LogManager::getInstance().log(std::string(_("[*] Developer Selbsteinschätzung: Konfidenz=")) + meta.confidence
            + _(", Externer Blocker=") + (meta.externalBlocker ? _("JA") : _("NEIN"))
            + _(", Begründung: ") + meta.reasoning + "\n");

        executor.extractAndSaveXmlFiles(result.rawResponse);
        std::string makeCmd = config_.get("Commands", "ToolMake", "make");
        setLoopState(LoopState::Verifying);
        bool ok = executor.finalizeOrRollback(bckTimestamp, "Developer-Implementierung umgesetzt", makeCmd);
        if (ok) {
            runReflectingPhase(domain, {1, "Initial Developer Run", ""}, 0);
        }
    }
    setLoopState(LoopState::Idle);
}

bool Orchestrator::runBuilder(int retryCount) {
    setLoopState(LoopState::Verifying);
    std::string domain = expStore_.detectDomain(collectExistingCode(projectDir_));
    const int maxRetries = expStore_.getMaxRetriesForDomain(domain);
    AgentExecutor executor(projectDir_, config_, useLlama_, llamaEndpoint_);
    std::string makeCmd = config_.get("Commands", "ToolMake", "make");
    std::string cleanCmd = config_.get("Commands", "ToolMakeClean", "make clean");
    
    core::LogManager::getInstance().log(std::string(_("[*] Builder-Durchlauf für Domäne '")) + domain + _("' (Versuch ") + std::to_string(retryCount + 1)
        + _(" von ") + std::to_string(maxRetries + 1) + _(")...\n"));
    executor.runBuild(cleanCmd);
    BuildResult buildRes = executor.executeBuildWithCapture(makeCmd);
    
    if (!buildRes.success) {
        if (retryCount < maxRetries) {
            core::LogManager::getInstance().log(std::string(_("[Loop] Runde ")) + std::to_string(retryCount + 1) + "/" + std::to_string(maxRetries)
                + _(": Kompilierung fehlgeschlagen, speise Fehler in Entwickler ein...\n"));

            std::string guardrails = expStore_.getGuardrailsPrompt(domain);
            std::string fixPrompt = getArtifactGuidelinesPrompt() +
                                    "Der Build ist mit folgendem Fehlercode (" + std::to_string(buildRes.exitCode) + ") fehlgeschlagen:\n"
                                    "=== COMPILER OUTPUT ===\n" + buildRes.output + "\n\n" +
                                    guardrails + "\n\n" +
                                    "=== BESTEHENDER CODE ===\n" + collectExistingCode(projectDir_) + "\n\n"
                                    "Bitte korrigiere die gemeldeten Compiler- und Linker-Fehler exakt. "
                                    "Gib zuerst den <meta> Block und danach die Dateien im XML-Format aus:\n"
                                    "<file path=\"relativer/pfad/zu/datei.cpp\"><![CDATA[\n// Quellcode...\n]]></file>";

            setLoopState(LoopState::Executing);
            AgentResult result = executor.runAgent("Developer", fixPrompt, "developer_fix.log");
            if (result.success) {
                ExecutionMetadata meta = FileExtractor::extractMetadata(result.rawResponse);
                core::LogManager::getInstance().log(std::string(_("[*] Developer Selbsteinschätzung (Fix): Konfidenz=")) + meta.confidence
                    + _(", Blocker=") + (meta.externalBlocker ? _("JA") : _("NEIN")) + "\n");
                executor.extractAndSaveXmlFiles(result.rawResponse);
                return runBuilder(retryCount + 1);
            }
        } else {
            core::LogManager::getInstance().log(std::string(_("[!] Maximale Anzahl an Korrekturversuchen (")) + std::to_string(maxRetries) + _(") erreicht. Abbruch.\n"));
            expStore_.recordFailure(domain);
        }
        setLoopState(LoopState::Idle);
        return false;
    }

    core::LogManager::getInstance().log(std::string(_("[*] Build erfolgreich nach ")) + std::to_string(retryCount + 1) + _(" Durchlauf(en).\n"));
    runReflectingPhase(domain, {1, "Builder Run", ""}, retryCount);
    setLoopState(LoopState::Idle);
    return true;
}

void Orchestrator::runTester() {
    AgentExecutor executor(projectDir_, config_, useLlama_, llamaEndpoint_);
    std::filesystem::path mfPath = std::filesystem::path(projectDir_) / "Makefile";
    std::string makefileContent = readFile(mfPath.string());
    if (makefileContent.empty()) {
        mfPath = std::filesystem::path(projectDir_) / "makefile";
        makefileContent = readFile(mfPath.string());
    }

    std::string testPrompt = "Analysiere den aktuellen Quellcode auf Bugs, Speicherlecks und Sicherheitslücken.\n\n";
    if (!makefileContent.empty()) {
        testPrompt += "=== DATEI: Makefile ===\n" + makefileContent + "\n\n";
    }
    testPrompt += "=== BESTEHENDER CODE ===\n" + collectExistingCode(projectDir_);
    
    AgentResult result = executor.runAgent("Tester", testPrompt, "tester_report.log");
    if (result.success) {
        std::string artTestRel = config_.get("Commands", "ArtTest", "docs/test_concept.md");
        std::filesystem::path targetPath = std::filesystem::path(projectDir_) / artTestRel;
        std::error_code ec;
        std::filesystem::create_directories(targetPath.parent_path(), ec);

        std::ofstream ofs(targetPath);
        if (ofs.is_open()) {
            ofs << result.rawResponse;
            ofs.close();
            core::LogManager::getInstance().log(std::string(_("[*] Testbericht gespeichert unter: ")) + targetPath.string() + "\n");
        }
    }
}

void Orchestrator::runDocGenerator() {
    AgentExecutor executor(projectDir_, config_, useLlama_, llamaEndpoint_);
    std::string existingCode = collectExistingCode(projectDir_);
    executor.generateFinalReport(projectDir_, existingCode);
}

void Orchestrator::runAutonomyLoop() {
    AgentExecutor executor(projectDir_, config_, useLlama_, llamaEndpoint_);

    std::filesystem::path resFile = getRedFlagResolutionFile(projectDir_);
    int resumeOption = 0;
    std::string resumeHint;
    int resumeStepId = -1;
    std::string resumeBckTimestamp;

    if (std::filesystem::exists(resFile)) {
        try {
            std::ifstream rfs(resFile);
            if (rfs.is_open()) {
                nlohmann::json rj;
                rfs >> rj;
                resumeOption = rj.value("option", 0);
                resumeHint = rj.value("hint", "");
            }
        } catch (...) {}

        RedFlagReport rfReport = loadRedFlagReport(projectDir_);
        resumeStepId = rfReport.stepId;
        resumeBckTimestamp = rfReport.backupTimestamp;

        clearRedFlag(projectDir_);
    }

    if (resumeOption == 3) {
        core::LogManager::getInstance().log(std::string(_("[*] Rote Fahne: Rollback auf Checkpoint ")) + resumeBckTimestamp + _(" angefordert.\n"));
        if (!resumeBckTimestamp.empty()) {
            executor.rollback(resumeBckTimestamp);
        }
        setLoopState(LoopState::Idle);
        return;
    }

    setLoopState(LoopState::Planning);
    
    std::string taskFile = projectDir_ + "/" + config_.get("Commands", "ArtTask", "docs/newtask.txt");
    std::string taskDesc = readFile(taskFile);
    if (taskDesc.empty()) {
        taskDesc = readFile(projectDir_ + "/docs/task.txt");
    }
    if (taskDesc.empty()) taskDesc = "Autonomer Optimierungs- und Entwicklungszyklus";

    std::string domain = expStore_.detectDomain(taskDesc);
    int maxRetries = expStore_.getMaxRetriesForDomain(domain);
    auto domExp = expStore_.getDomainExperience(domain);

    core::LogManager::getInstance().log(std::string(_("[*] Starte autonomen Etappen-Loop für Domäne '")) + domain
        + _("' (Reifegrad: ") + std::to_string(domExp.maturityLevel) + _(", Max Retries: ") + std::to_string(maxRetries) + _(")...\n"));

    std::string artManagerRel = config_.get("Commands", "ArtManager", "docs/manager_concept.md");
    std::filesystem::path conceptPath = std::filesystem::path(projectDir_) / artManagerRel;
    std::string conceptContent = readFile(conceptPath.string());
    if (conceptContent.empty()) {
        std::filesystem::path fallback1 = std::filesystem::path(projectDir_) / "docs/manager_concept.md";
        conceptContent = readFile(fallback1.string());
        if (conceptContent.empty()) {
            std::filesystem::path fallback2 = std::filesystem::path(projectDir_) / "docs/manager_concept.txt";
            conceptContent = readFile(fallback2.string());
        }
    }
    std::vector<TaskStep> steps;

    if (!conceptContent.empty()) {
        steps = FileExtractor::extractPlan(conceptContent);
    }

    if (steps.empty()) {
        core::LogManager::getInstance().log(_("[*] Kein vorhandener Etappenplan gefunden. Starte Manager zur Etappenzerlegung...\n"));
        steps = runManager(taskDesc);
    }

    if (steps.empty()) {
        core::LogManager::getInstance().log(_("[*] Fallback: Einzelschritt-Abarbeitung für gesamte Aufgabe.\n"));
        steps.push_back({1, "Gesamtaufgabe umsetzen", taskDesc});
    }

    std::string makeCmd = config_.get("Commands", "ToolMake", "make");
    size_t totalSteps = steps.size();

    for (size_t idx = 0; idx < totalSteps; ++idx) {
        const auto& step = steps[idx];

        if (resumeOption == 2 && step.id <= resumeStepId) {
            core::LogManager::getInstance().log(std::string(_("[*] Wiederaufnahme: Überspringe Teilschritt ")) + std::to_string(step.id) + " (" + step.title + _(").\n"));
            continue;
        }
        if (resumeOption == 1 && step.id < resumeStepId) {
            continue;
        }

        std::string stepDomain = expStore_.detectDomain(step.title + " " + step.description);
        int stepMaxRetries = expStore_.getMaxRetriesForDomain(stepDomain);
        std::string guardrails = expStore_.getGuardrailsPrompt(stepDomain);

        setLoopState(LoopState::Executing);
        core::LogManager::getInstance().log(std::string(_("\n=================================================================\n"
            "[Schritt ")) + std::to_string(idx + 1) + "/" + std::to_string(totalSteps) + "] " + step.title
            + _(" [Domäne: ") + stepDomain + _(", Retries: ") + std::to_string(stepMaxRetries) + _("]\n"
            "Ziel & Kriterium: ") + step.description + _("\n"
            "=================================================================\n"));

        std::string bckTimestamp = executor.createBackupBeforeChange();

        std::string stepPrompt = getArtifactGuidelinesPrompt() +
                                 "Setze gezielt folgenden Teilschritt um:\n"
                                 "[Schritt " + std::to_string(step.id) + "] " + step.title + "\n" +
                                 "Beschreibung: " + step.description + "\n\n" +
                                 guardrails + "\n\n" +
                                 "=== BESTEHENDER CODE ===\n" + collectExistingCode(projectDir_) + "\n\n"
                                 "WICHTIG: Gib zuerst den <meta>-Block mit Konfidenz und Begründung aus und "
                                 "danach alle erstellten oder modifizierten Dateien als XML (<file path=...>).\n";

        if (resumeOption == 1 && step.id == resumeStepId && !resumeHint.empty()) {
            core::LogManager::getInstance().log(std::string(_("[*] Wende Benutzerhinweis auf Schritt ")) + std::to_string(step.id) + _(" an: ") + resumeHint + "\n");
            stepPrompt += "\n=== BENUTZERHINWEIS ZUR WEITERARBEIT ===\n" + resumeHint + "\n";
            expStore_.addGuardrail(stepDomain, "Benutzer-Leitplanke: " + resumeHint);
            resumeHint.clear();
        }

        AgentResult devRes = executor.runAgent("Developer", stepPrompt, "step_" + std::to_string(step.id) + ".log");
        if (!devRes.success) {
            core::LogManager::getInstance().log(std::string(_("[!] Entwickler-Antwort für Schritt ")) + std::to_string(step.id) + _(" fehlgeschlagen. Rollback...\n"));
            executor.rollback(bckTimestamp);
            setLoopState(LoopState::Idle);
            return;
        }

        ExecutionMetadata meta = FileExtractor::extractMetadata(devRes.rawResponse);
        core::LogManager::getInstance().log(std::string(_("[Schritt ")) + std::to_string(idx + 1) + "/" + std::to_string(totalSteps) + "] " + step.title
            + _(" (Rolle: Developer, Konfidenz: ") + meta.confidence
            + _(", Externer Blocker: ") + (meta.externalBlocker ? _("JA") : _("NEIN")) + _(")\n"));

        executor.extractAndSaveXmlFiles(devRes.rawResponse);

        bool stepSuccess = false;
        std::string previousCompilerOutput = "";

        for (int retry = 0; retry <= stepMaxRetries; ++retry) {
            setLoopState(LoopState::Verifying);
            BuildResult bRes = executor.executeBuildWithCapture(makeCmd);

            if (bRes.success) {
                core::LogManager::getInstance().log(std::string(_("[*] Schritt ")) + std::to_string(step.id) + _(" erfolgreich gebaut und verifiziert.\n"));
                executor.finalizeOrRollback(bckTimestamp, "Schritt " + std::to_string(step.id) + ": " + step.title, "true");
                stepSuccess = true;
                runReflectingPhase(stepDomain, step, retry);
                break;
            }

            setLoopState(LoopState::Evaluating);

            if (meta.externalBlocker) {
                std::string blockerReason = "Externer Blocker vermutet: " +
                                            (meta.reasoning.empty() ? "System- oder Bibliotheksfehler" : meta.reasoning);
                triggerRedFlag(step, retry + 1, blockerReason, bRes.output, bckTimestamp);
                return;
            }

            // Stufe 1: Sofortige Rote Fahne bei geringer Konfidenz
            if (meta.confidence == "LOW" || (domExp.maturityLevel == 1 && retry >= 1 && meta.confidence == "MEDIUM")) {
                std::string confReason = "Geringe Konfidenz des Entwicklers bei Kompilierfehler (Reifegrad " +
                                         std::to_string(domExp.maturityLevel) + "): " +
                                         (meta.reasoning.empty() ? "Unsichere Codebasis" : meta.reasoning);
                triggerRedFlag(step, retry + 1, confReason, bRes.output, bckTimestamp);
                return;
            }

            if (!previousCompilerOutput.empty() && trimString(bRes.output) == trimString(previousCompilerOutput)) {
                triggerRedFlag(step, retry + 1, "Kreisdrehen erkannt: Der Compiler meldet denselben Fehler wie im vorherigen Versuch.",
                               bRes.output, bckTimestamp);
                return;
            }

            if (retry >= stepMaxRetries) {
                triggerRedFlag(step, retry + 1, "Schritt-Budget erschöpft (" + std::to_string(stepMaxRetries + 1) + " Fehlversuche).",
                               bRes.output, bckTimestamp);
                return;
            }

            previousCompilerOutput = bRes.output;

            core::LogManager::getInstance().log(std::string(_("[Loop] Schritt ")) + std::to_string(step.id) + _(" | Korrekturversuch ") + std::to_string(retry + 1) + "/" + std::to_string(stepMaxRetries)
                + _(": Kompilierung fehlgeschlagen, speise Fehler in Entwickler ein...\n"));

            std::string fixPrompt = getArtifactGuidelinesPrompt() +
                                    "Der Build für Schritt " + std::to_string(step.id) + " (" + step.title +
                                    ") ist mit folgendem Fehlercode (" + std::to_string(bRes.exitCode) + ") fehlgeschlagen:\n"
                                    "=== COMPILER OUTPUT ===\n" + bRes.output + "\n\n" +
                                    guardrails + "\n\n" +
                                    "=== BESTEHENDER CODE ===\n" + collectExistingCode(projectDir_) + "\n\n"
                                    "Bitte korrigiere die gemeldeten Fehler. Gib vor dem Code den <meta> Block an.";

            setLoopState(LoopState::Executing);
            AgentResult fixRes = executor.runAgent("Developer", fixPrompt, "step_" + std::to_string(step.id) + "_fix.log");
            if (fixRes.success) {
                meta = FileExtractor::extractMetadata(fixRes.rawResponse);
                core::LogManager::getInstance().log(std::string(_("[Korrektur] Konfidenz: ")) + meta.confidence + _(", Begründung: ") + meta.reasoning + "\n");
                executor.extractAndSaveXmlFiles(fixRes.rawResponse);
            } else {
                core::LogManager::getInstance().log(_("[!] Korrekturanfrage fehlgeschlagen.\n"));
                triggerRedFlag(step, retry + 1, "Korrekturanfrage an Entwickler fehlgeschlagen.", bRes.output, bckTimestamp);
                return;
            }
        }

        if (!stepSuccess) {
            core::LogManager::getInstance().log(std::string(_("[!] Schritt ")) + std::to_string(step.id) + _(" konnte nicht erfolgreich fertiggestellt werden.\n"));
            return;
        }
    }

    setLoopState(LoopState::Completed);
    core::LogManager::getInstance().log(std::string(_("\n[✓] Alle ")) + std::to_string(totalSteps) + _(" Etappen erfolgreich abgeschlossen, validiert und Wissen vertieft!\n"));
    setLoopState(LoopState::Idle);
}

void Orchestrator::runSafeTask(const std::string& taskDescription) {
    AgentExecutor executor(projectDir_, config_, useLlama_, llamaEndpoint_);
    std::string domain = expStore_.detectDomain(taskDescription);
    std::string guardrails = expStore_.getGuardrailsPrompt(domain);

    std::string taskPrompt = getArtifactGuidelinesPrompt() +
                             "Führe folgende präzise Aufgabe aus:\n" + taskDescription + "\n\n" +
                             guardrails + "\n\n" +
                             "=== BESTEHENDER CODE ===\n" + collectExistingCode(projectDir_);
                             
    std::string makeCmd = config_.get("Commands", "ToolMake", "make");
    std::string bckTimestamp = executor.createBackupBeforeChange();
    AgentResult result = executor.runAgent("Task", taskPrompt, "task_execution.log");
    if (result.success) {
        ExecutionMetadata meta = FileExtractor::extractMetadata(result.rawResponse);
        core::LogManager::getInstance().log(std::string(_("[Task] Konfidenz: ")) + meta.confidence
            + _(", Externer Blocker: ") + (meta.externalBlocker ? _("JA") : _("NEIN")) + "\n");
        executor.extractAndSaveXmlFiles(result.rawResponse);
        // Bei der Einzelaufgabe darf kein automatischer Rollback ausgeführt werden, um die Ergebnisse zu bewahren.
        bool ok = executor.finalizeOrRollback(bckTimestamp, taskDescription, makeCmd, nullptr, false);
        if (ok) {
            runReflectingPhase(domain, {1, taskDescription, ""}, 0);
        }
    }
}

int Orchestrator::runFromCli(int argc, char* argv[]) {
    if (argc < 2) {
        printHelp(argv[0]);
        return 1;
    }
    
    std::string command = argv[1];
    std::string taskArg = "";
    std::string reqFile = "";
    
    for (int i = 2; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-req" && i + 1 < argc) {
            reqFile = argv[++i];
        } else if (arg == "--workspace" && i + 1 < argc) {
            setProjectDir(argv[++i]);
        } else if (arg == "--llama") {
            std::string endpoint = config_.get("Llama", "Endpoint", "http://localhost:11434/v1");
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                endpoint = argv[++i];
            }
            setUseLlama(true, endpoint);
        } else if (arg == "--model" && i + 1 < argc) {
            std::string customModel = argv[++i];
            config_.set("Llama", "ModelId", customModel);
            config_.set("Gemini", "ModelId", customModel);
        } else {
            if (!taskArg.empty()) taskArg += " ";
            taskArg += arg;
        }
    }
    
    std::string reqContent = "";
    if (!reqFile.empty()) {
        reqContent = readFile(reqFile);
        if (reqContent.empty()) {
            std::string altPath = projectDir_ + "/" + reqFile;
            reqContent = readFile(altPath);
        }
    }
    
    OrchestratorLock lock;
    OrchestratorLock::globalLock = &lock;
    
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    if (command == "manager") {
        std::string targetTask = taskArg;
        if (!reqContent.empty()) {
            targetTask = reqContent;
        } else if (targetTask.empty()) {
            targetTask = config_.get("Commands", "ArtRequirements", "docs/requirements.txt");
        }
        runManager(targetTask);
    } else if (command == "developer") {
        runDeveloper();
    } else if (command == "builder") {
        runBuilder();
    } else if (command == "tester") {
        runTester();
    } else if (command == "doc" || command == "docs") {
        runDocGenerator();
    } else if (command == "loop") {
        runAutonomyLoop();
    } else if (command == "resume") {
        int option = 1;
        try {
            if (!taskArg.empty()) option = std::stoi(taskArg);
        } catch (...) { option = 1; }
        saveResolution(projectDir_, option, reqContent);
        runAutonomyLoop();
    } else if (command == "task") {
        std::string finalTask = taskArg;
        if (!reqContent.empty()) {
            if (!finalTask.empty() && finalTask != "Inkrementelle Anpassung") {
                finalTask = finalTask + "\n\nAnforderungen / Kontext:\n" + reqContent;
            } else {
                finalTask = reqContent;
            }
        }
        if (finalTask.empty()) {
            finalTask = "Inkrementelle Anpassung";
        }
        runSafeTask(finalTask);
    } else {
        core::LogManager::getInstance().log(std::string(_("[!] Unbekannter Befehl: ")) + command + "\n");
        printHelp(argv[0]);
        return 1;
    }
    
    return 0;
}
