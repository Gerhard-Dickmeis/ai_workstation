/**
 * @file GitParser.cpp
 * @brief Implementierung der Klasse GitParser zum Parsen von Git CLI-Ausgaben.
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

#include "core/GitParser.hpp"
#include <sstream>
#include <regex>
#include <algorithm>
#include <cctype>
#include <filesystem>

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

std::string GitParser::trim(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, last - first + 1);
}

std::string GitParser::unquotePath(const std::string& path) {
    if (path.size() >= 2 && path.front() == '"' && path.back() == '"') {
        return path.substr(1, path.size() - 2);
    }
    return path;
}

GitFileStatus GitParser::parseStatusCode(char code) {
    switch (code) {
        case 'M': return GitFileStatus::Modified;
        case 'A': return GitFileStatus::Added;
        case 'D': return GitFileStatus::Deleted;
        case 'R': return GitFileStatus::Renamed;
        case 'C': return GitFileStatus::Copied;
        case '?': return GitFileStatus::Untracked;
        case '!': return GitFileStatus::Ignored;
        case 'U': return GitFileStatus::Conflict;
        case ' ': return GitFileStatus::Unmodified;
        default:  return GitFileStatus::Unknown;
    }
}

std::string GitParser::statusToString(GitFileStatus status) {
    switch (status) {
        case GitFileStatus::Unmodified: return "Unverändert";
        case GitFileStatus::Modified:   return "Modifiziert";
        case GitFileStatus::Added:      return "Hinzugefügt";
        case GitFileStatus::Deleted:    return "Gelöscht";
        case GitFileStatus::Renamed:    return "Umbenannt";
        case GitFileStatus::Copied:     return "Kopiert";
        case GitFileStatus::Untracked:  return "Nicht verfolgt";
        case GitFileStatus::Ignored:    return "Ignoriert";
        case GitFileStatus::Conflict:   return "Konflikt";
        case GitFileStatus::Unknown:
        default:                        return "Unbekannt";
    }
}

std::string GitParser::statusToShortCode(GitFileStatus status) {
    switch (status) {
        case GitFileStatus::Unmodified: return " ";
        case GitFileStatus::Modified:   return "M";
        case GitFileStatus::Added:      return "A";
        case GitFileStatus::Deleted:    return "D";
        case GitFileStatus::Renamed:    return "R";
        case GitFileStatus::Copied:     return "C";
        case GitFileStatus::Untracked:  return "?";
        case GitFileStatus::Ignored:    return "!";
        case GitFileStatus::Conflict:   return "U";
        case GitFileStatus::Unknown:
        default:                        return "?";
    }
}

GitStatus GitParser::parseStatus(const std::string& output) {
    GitStatus status;
    status.is_repo = true;

    std::istringstream stream(output);
    std::string line;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) continue;

        // Branch-Kopfzeile erkennen: "## <branch>...<upstream> [ahead X, behind Y]"
        if (line.rfind("## ", 0) == 0) {
            std::string branchHeader = line.substr(3);

            // Prüfung auf Detached HEAD oder Empty Repo
            if (branchHeader.rfind("No commits yet on ", 0) == 0) {
                status.current_branch = trim(branchHeader.substr(18));
                continue;
            } else if (branchHeader.rfind("Initial commit on ", 0) == 0) {
                status.current_branch = trim(branchHeader.substr(18));
                continue;
            } else if (branchHeader.rfind("HEAD (no branch)", 0) == 0) {
                status.current_branch = "HEAD (kein Branch)";
                continue;
            }

            // Upstream- und Ahead/Behind-Informationen parsen
            size_t bracketOpen = branchHeader.find(" [");
            std::string trackingPart;
            if (bracketOpen != std::string::npos) {
                trackingPart = branchHeader.substr(bracketOpen + 2);
                size_t bracketClose = trackingPart.find(']');
                if (bracketClose != std::string::npos) {
                    trackingPart = trackingPart.substr(0, bracketClose);
                }
                branchHeader = branchHeader.substr(0, bracketOpen);

                // Ahead / Behind auswerten
                std::regex aheadRegex(R"(ahead\s+(\d+))");
                std::smatch aheadMatch;
                if (std::regex_search(trackingPart, aheadMatch, aheadRegex)) {
                    status.ahead = std::stoi(aheadMatch[1]);
                }

                std::regex behindRegex(R"(behind\s+(\d+))");
                std::smatch behindMatch;
                if (std::regex_search(trackingPart, behindMatch, behindRegex)) {
                    status.behind = std::stoi(behindMatch[1]);
                }
            }

            // Branch und Upstream trennen
            size_t dotsPos = branchHeader.find("...");
            if (dotsPos != std::string::npos) {
                status.current_branch = branchHeader.substr(0, dotsPos);
                status.upstream_branch = branchHeader.substr(dotsPos + 3);
            } else {
                status.current_branch = trim(branchHeader);
            }
            continue;
        }

        // Dateien im Porcelain-Format: "XY <path>" oder "XY <old_path> -> <path>"
        if (line.size() >= 3) {
            char codeIndex = line[0];
            char codeWorktree = line[1];
            std::string pathPart = line.substr(3);

            GitFileEntry entry;
            entry.index_status = parseStatusCode(codeIndex);
            entry.worktree_status = parseStatusCode(codeWorktree);

            // Staged / Unstaged Kennzeichen
            entry.staged = (codeIndex != ' ' && codeIndex != '?' && codeIndex != '!');
            entry.unstaged = (codeWorktree != ' ' && codeWorktree != '?' && codeWorktree != '!');

            // Pfad und evtl. Rename zerlegen
            size_t arrowPos = pathPart.find(" -> ");
            if (arrowPos != std::string::npos) {
                entry.old_path = unquotePath(pathPart.substr(0, arrowPos));
                entry.path = unquotePath(pathPart.substr(arrowPos + 4));
            } else {
                entry.path = unquotePath(pathPart);
            }

            // Versteckte Ordner (wie .orchestrator) strikt ignorieren
            if (hasHiddenComponent(entry.path) || (!entry.old_path.empty() && hasHiddenComponent(entry.old_path))) {
                continue;
            }

            // Primärstatus priorisiert ermitteln
            if (codeIndex == '?' || codeWorktree == '?') {
                entry.status = GitFileStatus::Untracked;
            } else if (codeIndex == '!' || codeWorktree == '!') {
                entry.status = GitFileStatus::Ignored;
            } else if (codeIndex == 'U' || codeWorktree == 'U') {
                entry.status = GitFileStatus::Conflict;
            } else if (codeIndex == 'R' || codeWorktree == 'R') {
                entry.status = GitFileStatus::Renamed;
            } else if (codeIndex == 'A' || codeWorktree == 'A') {
                entry.status = GitFileStatus::Added;
            } else if (codeIndex == 'D' || codeWorktree == 'D') {
                entry.status = GitFileStatus::Deleted;
            } else if (codeIndex == 'M' || codeWorktree == 'M') {
                entry.status = GitFileStatus::Modified;
            } else if (codeIndex == 'C' || codeWorktree == 'C') {
                entry.status = GitFileStatus::Copied;
            } else {
                entry.status = GitFileStatus::Unmodified;
            }

            status.files.push_back(std::move(entry));
        }
    }

    return status;
}

std::vector<GitBranch> GitParser::parseBranches(const std::string& output) {
    std::vector<GitBranch> branches;
    std::istringstream stream(output);
    std::string line;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.size() < 2) continue;

        bool isCurrent = (line[0] == '*');
        std::string content = trim(line.substr(2));
        if (content.empty()) continue;

        // Header wie "remotes/origin/HEAD -> origin/main" überspringen
        if (content.find("->") != std::string::npos && content.find("HEAD") != std::string::npos) {
            continue;
        }

        std::istringstream lineStream(content);
        std::string branchName;
        lineStream >> branchName;
        if (branchName.empty()) continue;

        GitBranch branch;
        branch.name = branchName;
        branch.is_current = isCurrent;
        branch.is_remote = (branchName.rfind("remotes/", 0) == 0 || branchName.rfind("origin/", 0) == 0);

        // Name für Remotes bereinigen
        if (branch.name.rfind("remotes/", 0) == 0) {
            branch.name = branch.name.substr(8);
        }

        // Upstream- und Ahead/Behind-Informationen parsen
        size_t bOpen = content.find('[');
        size_t bClose = content.find(']');
        if (bOpen != std::string::npos && bClose != std::string::npos && bClose > bOpen) {
            std::string bracketContent = content.substr(bOpen + 1, bClose - bOpen - 1);
            size_t colon = bracketContent.find(':');
            if (colon != std::string::npos) {
                branch.upstream = bracketContent.substr(0, colon);
                std::string tracking = bracketContent.substr(colon + 1);

                std::regex aheadRegex(R"(ahead\s+(\d+))");
                std::smatch aheadMatch;
                if (std::regex_search(tracking, aheadMatch, aheadRegex)) {
                    branch.ahead = std::stoi(aheadMatch[1]);
                }

                std::regex behindRegex(R"(behind\s+(\d+))");
                std::smatch behindMatch;
                if (std::regex_search(tracking, behindMatch, behindRegex)) {
                    branch.behind = std::stoi(behindMatch[1]);
                }
            } else {
                branch.upstream = bracketContent;
            }
        }

        branches.push_back(std::move(branch));
    }

    return branches;
}

std::vector<GitCommit> GitParser::parseLog(const std::string& output) {
    std::vector<GitCommit> commits;
    if (output.empty()) return commits;

    if (output.find('\x1e') != std::string::npos || output.find('\x1f') != std::string::npos) {
        std::string currentRecord;
        std::istringstream stream(output);
        std::string record;

        while (std::getline(stream, record, '\x1e')) {
            if (record.empty()) continue;
            std::vector<std::string> fields;
            std::istringstream fieldStream(record);
            std::string field;

            while (std::getline(fieldStream, field, '\x1f')) {
                fields.push_back(field);
            }

            if (fields.size() >= 6) {
                GitCommit commit;
                commit.hash = trim(fields[0]);
                commit.short_hash = trim(fields[1]);
                commit.author = trim(fields[2]);
                commit.email = trim(fields[3]);
                commit.date = trim(fields[4]);
                commit.message = trim(fields[5]);
                commits.push_back(std::move(commit));
            }
        }
        return commits;
    }

    std::istringstream stream(output);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string trimmed = trim(line);
        if (trimmed.empty()) continue;

        size_t firstSpace = trimmed.find(' ');
        if (firstSpace != std::string::npos) {
            GitCommit commit;
            commit.short_hash = trimmed.substr(0, firstSpace);
            commit.hash = commit.short_hash;
            commit.message = trimmed.substr(firstSpace + 1);
            commits.push_back(std::move(commit));
        }
    }

    return commits;
}

std::vector<GitFileDiff> GitParser::parseDiff(const std::string& diff_output) {
    std::vector<GitFileDiff> fileDiffs;
    if (diff_output.empty()) return fileDiffs;

    std::istringstream stream(diff_output);
    std::string line;

    GitFileDiff currentDiff;
    GitDiffHunk currentHunk;
    bool inHunk = false;
    bool hasDiff = false;

    int oldLineCursor = 0;
    int newLineCursor = 0;

    auto finishCurrentHunk = [&]() {
        if (inHunk) {
            currentDiff.hunks.push_back(std::move(currentHunk));
            currentHunk = GitDiffHunk();
            inHunk = false;
        }
    };

    auto finishCurrentFile = [&]() {
        finishCurrentHunk();
        if (hasDiff) {
            if (!hasHiddenComponent(currentDiff.file_path)) {
                fileDiffs.push_back(std::move(currentDiff));
            }
            currentDiff = GitFileDiff();
            hasDiff = false;
        }
    };

    std::regex hunkRegex(R"(^@@\s+-(\d+)(?:,(\d+))?\s+\+(\d+)(?:,(\d+))?\s+@@(.*)$)");

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (line.rfind("diff --git ", 0) == 0) {
            finishCurrentFile();
            hasDiff = true;

            std::string filesPart = line.substr(11);
            size_t bPos = filesPart.find(" b/");
            if (bPos != std::string::npos) {
                std::string fileA = filesPart.substr(2, bPos - 2);
                std::string fileB = filesPart.substr(bPos + 3);
                currentDiff.old_file_path = unquotePath(fileA);
                currentDiff.file_path = unquotePath(fileB);
            }
            continue;
        }

        if (line.find("Binary files ") != std::string::npos && line.find("differ") != std::string::npos) {
            currentDiff.is_binary = true;
            continue;
        }

        std::smatch match;
        if (std::regex_match(line, match, hunkRegex)) {
            finishCurrentHunk();
            inHunk = true;

            currentHunk.header = line;
            currentHunk.old_start = std::stoi(match[1]);
            currentHunk.old_lines = match[2].matched ? std::stoi(match[2]) : 1;
            currentHunk.new_start = std::stoi(match[3]);
            currentHunk.new_lines = match[4].matched ? std::stoi(match[4]) : 1;

            oldLineCursor = currentHunk.old_start;
            newLineCursor = currentHunk.new_start;
            continue;
        }

        if (inHunk && !line.empty()) {
            char prefix = line[0];
            std::string text = line.substr(1);

            GitDiffLine diffLine;
            diffLine.text = text;

            if (prefix == '+') {
                diffLine.type = GitDiffLine::Type::Addition;
                diffLine.new_line_num = newLineCursor++;
                currentDiff.additions++;
                currentHunk.lines.push_back(std::move(diffLine));
            } else if (prefix == '-') {
                diffLine.type = GitDiffLine::Type::Deletion;
                diffLine.old_line_num = oldLineCursor++;
                currentDiff.deletions++;
                currentHunk.lines.push_back(std::move(diffLine));
            } else if (prefix == ' ') {
                diffLine.type = GitDiffLine::Type::Context;
                diffLine.old_line_num = oldLineCursor++;
                diffLine.new_line_num = newLineCursor++;
                currentHunk.lines.push_back(std::move(diffLine));
            } else if (prefix == '\\') {
                diffLine.type = GitDiffLine::Type::Header;
                currentHunk.lines.push_back(std::move(diffLine));
            }
        }
    }

    finishCurrentFile();
    return fileDiffs;
}

GitFileDiff GitParser::parseSingleFileDiff(const std::string& diff_output) {
    auto diffs = parseDiff(diff_output);
    if (!diffs.empty()) {
        return diffs.front();
    }
    return GitFileDiff();
}

} // namespace core
