/**
 * @file GitController.cpp
 * @brief Implementierung der Klasse GitController zur Steuerung von Git-Befehlen.
 * @author Gerhard Dickmeis
 * @date 2026-04-03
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

#include "core/GitController.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <array>
#include <sys/wait.h>

namespace core {

namespace {

/**
 * @brief Prüft, ob ein Dateipfad versteckte Verzeichnisbestandteile (wie z. B. .orchestrator) enthält.
 */
bool hasHiddenComponent(const std::string& path) {
    std::filesystem::path p(path);
    for (const auto& part : p) {
        std::string s = part.string();
        if (!s.empty() && s[0] == '.' && s != "." && s != "..") {
            return true;
        }
    }
    return false;
}

} // anonymer Namespace

GitController::GitController(const std::string& repoPath)
    : m_repoPath(repoPath.empty() ? std::filesystem::current_path().string() : repoPath) {
}

void GitController::setRepoPath(const std::string& repoPath) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    m_repoPath = repoPath.empty() ? std::filesystem::current_path().string() : repoPath;
}

const std::string& GitController::getRepoPath() const {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    return m_repoPath;
}

std::string GitController::escapeShellArg(const std::string& arg) {
    std::string result = "'";
    for (char c : arg) {
        if (c == '\'') {
            result += "'\\''";
        } else {
            result += c;
        }
    }
    result += "'";
    return result;
}

bool GitController::executeCommand(const std::string& gitArgs, std::string* output, int* exitCode) const {
    std::string fullCmd;
    {
        std::string path = m_repoPath.empty() ? std::filesystem::current_path().string() : m_repoPath;
        fullCmd = "git -C " + escapeShellArg(path) + " " + gitArgs + " 2>&1";
    }

    FILE* pipe = popen(fullCmd.c_str(), "r");
    if (!pipe) {
        if (exitCode) *exitCode = -1;
        if (output) *output = "popen() fehlgeschlagen";
        return false;
    }

    std::array<char, 512> buffer;
    std::string captured;
    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
        captured += buffer.data();
    }

    int pcloseStatus = pclose(pipe);
    int status = -1;
    if (WIFEXITED(pcloseStatus)) {
        status = WEXITSTATUS(pcloseStatus);
    }

    if (exitCode) *exitCode = status;
    if (output) *output = std::move(captured);

    return (status == 0);
}

bool GitController::isGitRepo() const {
    std::string out;
    int code = -1;
    bool ok = executeCommand("rev-parse --is-inside-work-tree", &out, &code);
    return ok && code == 0 && out.find("true") != std::string::npos;
}

bool GitController::initRepo() {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    std::string out;
    int code = -1;
    bool ok = executeCommand("init", &out, &code);
    if (ok) {
        ensureGitIgnore();
    }
    return ok;
}

void GitController::ensureGitIgnore() const {
    std::filesystem::path repo(m_repoPath);
    std::filesystem::path giPath = repo / ".gitignore";
    bool needOrchestrator = true;
    bool needBuild = true;
    bool needBin = true;

    if (std::filesystem::exists(giPath)) {
        std::ifstream ifs(giPath);
        std::string line;
        while (std::getline(ifs, line)) {
            if (line.find(".orchestrator") != std::string::npos) needOrchestrator = false;
            if (line.find("build/") != std::string::npos) needBuild = false;
            if (line.find("bin/") != std::string::npos) needBin = false;
        }
    }

    if (needOrchestrator || needBuild || needBin) {
        std::ofstream ofs(giPath, std::ios::app);
        if (ofs.is_open()) {
            if (needOrchestrator) ofs << ".orchestrator/\n";
            if (needBuild) ofs << "build/\n";
            if (needBin) ofs << "bin/\n";
        }
    }
}

GitStatus GitController::getStatus() const {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (!isGitRepo()) {
        GitStatus st;
        st.is_repo = false;
        return st;
    }

    std::string out;
    int code = -1;
    bool ok = executeCommand("status --porcelain=v1 -b -uall", &out, &code);
    if (!ok) {
        GitStatus st;
        st.is_repo = false;
        return st;
    }

    return GitParser::parseStatus(out);
}

std::vector<GitBranch> GitController::getBranches() const {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (!isGitRepo()) return {};

    std::string out;
    int code = -1;
    executeCommand("branch -a -vv", &out, &code);
    if (code != 0) return {};

    return GitParser::parseBranches(out);
}

std::vector<GitCommit> GitController::getLog(int maxCount) const {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (!isGitRepo()) return {};

    std::string cmd = "log -n " + std::to_string(maxCount) +
                      " --pretty=format:\"%H%x1f%h%x1f%an%x1f%ae%x1f%ad%x1f%s%x1e\" --date=short";
    std::string out;
    int code = -1;
    executeCommand(cmd, &out, &code);
    if (code != 0) return {};

    return GitParser::parseLog(out);
}

std::string GitController::getRawDiff(const std::string& filePath, bool staged) const {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    std::string cmd = "diff ";
    if (staged) {
        cmd += "--staged ";
    }
    if (!filePath.empty()) {
        cmd += "-- " + escapeShellArg(filePath);
    }

    std::string out;
    executeCommand(cmd, &out);
    return out;
}

GitFileDiff GitController::getDiff(const std::string& filePath, bool staged) const {
    std::string raw = getRawDiff(filePath, staged);
    return GitParser::parseSingleFileDiff(raw);
}

std::vector<GitFileDiff> GitController::getAllDiffs(bool staged) const {
    std::string raw = getRawDiff("", staged);
    return GitParser::parseDiff(raw);
}

bool GitController::stageFile(const std::string& filePath) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (filePath.empty() || hasHiddenComponent(filePath)) return false;
    std::string cmd = "add -- " + escapeShellArg(filePath);
    return executeCommand(cmd);
}

bool GitController::unstageFile(const std::string& filePath) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (filePath.empty()) return false;

    std::string cmd = "restore --staged -- " + escapeShellArg(filePath);
    if (executeCommand(cmd)) {
        return true;
    }
    return executeCommand("reset HEAD -- " + escapeShellArg(filePath));
}

bool GitController::stageAll() {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    ensureGitIgnore();
    return executeCommand("add -A");
}

bool GitController::unstageAll() {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (executeCommand("restore --staged .")) {
        return true;
    }
    return executeCommand("reset HEAD");
}

bool GitController::commit(const std::string& message) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (message.empty()) return false;
    std::string cmd = "commit -m " + escapeShellArg(message);
    return executeCommand(cmd);
}

bool GitController::createBranch(const std::string& branchName, bool checkout) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (branchName.empty()) return false;

    std::string cmd;
    if (checkout) {
        cmd = "checkout -b " + escapeShellArg(branchName);
    } else {
        cmd = "branch " + escapeShellArg(branchName);
    }
    return executeCommand(cmd);
}

bool GitController::checkoutBranch(const std::string& branchName) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (branchName.empty()) return false;
    return executeCommand("checkout " + escapeShellArg(branchName));
}

bool GitController::mergeBranches(const std::string& sourceBranch, const std::string& targetBranch, std::string* output) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (sourceBranch.empty() || targetBranch.empty() || sourceBranch == targetBranch) {
        if (output) *output = "Quell- und Zielbranch dürfen nicht identisch oder leer sein.";
        return false;
    }

    if (!isGitRepo()) {
        if (output) *output = "Kein Git-Repository vorhanden.";
        return false;
    }

    GitStatus st = getStatus();
    std::string current = st.current_branch;

    // Falls wir noch nicht auf dem targetBranch sind, dorthin wechseln
    if (current != targetBranch) {
        std::string checkoutOut;
        int exitCode = -1;
        bool checkedOut = executeCommand("checkout " + escapeShellArg(targetBranch), &checkoutOut, &exitCode);
        if (!checkedOut || exitCode != 0) {
            if (output) {
                *output = "Konnte nicht auf Ziel-Branch '" + targetBranch + "' wechseln:\n" + checkoutOut;
            }
            return false;
        }
    }

    // Nun git merge <sourceBranch> ausführen
    std::string mergeCmd = "merge " + escapeShellArg(sourceBranch);
    int mergeCode = -1;
    bool ok = executeCommand(mergeCmd, output, &mergeCode);
    return ok && mergeCode == 0;
}

bool GitController::discardChanges(const std::string& filePath) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    if (filePath.empty()) return false;

    std::string fullPath = (std::filesystem::path(m_repoPath) / filePath).string();
    if (std::filesystem::exists(fullPath)) {
        std::string statusOut;
        executeCommand("status --porcelain=v1 -- " + escapeShellArg(filePath), &statusOut);
        if (statusOut.rfind("??", 0) == 0) {
            std::error_code ec;
            return std::filesystem::remove(fullPath, ec);
        }
    }

    std::string cmd = "restore -- " + escapeShellArg(filePath);
    if (executeCommand(cmd)) {
        return true;
    }
    return executeCommand("checkout -- " + escapeShellArg(filePath));
}

bool GitController::push(std::string* output) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    int exitCode = -1;
    bool ok = executeCommand("push", output, &exitCode);

    if (!ok && output && output->find("--set-upstream") != std::string::npos) {
        GitStatus st = getStatus();
        if (!st.current_branch.empty()) {
            std::string retryOut;
            int retryCode = -1;
            std::string cmd = "push --set-upstream origin " + escapeShellArg(st.current_branch);
            bool retryOk = executeCommand(cmd, &retryOut, &retryCode);
            *output += "\n" + retryOut;
            return retryOk;
        }
    }
    return ok;
}

bool GitController::pull(std::string* output) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    return executeCommand("pull", output);
}

bool GitController::fetch(std::string* output) {
    std::lock_guard<std::recursive_mutex> lock(m_mutex);
    return executeCommand("fetch", output);
}

} // namespace core
