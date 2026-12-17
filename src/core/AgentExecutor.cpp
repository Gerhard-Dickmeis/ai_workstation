/**
 * @file AgentExecutor.cpp
 * @brief Implementierung der AgentExecutor-Klasse zur Steuerung und Orchestrierung von KI-Agenten.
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

#include "AgentExecutor.hpp"
#include "ConfigManager.hpp"
#include "core/FileExtractor.hpp"
#include "core/LogManager.h"
#include <giomm/file.h>
#include <glibmm/i18n.h>
#include <fstream>
#include <sstream>
#include <regex>
#include <filesystem>
#include <chrono>
#include <iomanip>
#include <map>
#include <cstdio>
#include <algorithm>
#include <cctype>
#include <sys/wait.h>

AgentExecutor::AgentExecutor(const std::string& projectDir, const IniConfig& config,
                             bool useLlama, const std::string& llamaEndpoint)
    : projectDir_(projectDir), config_(config),
      client_(useLlama ? config.get("Llama", "ModelId", "llama3")
                       : config.get("Gemini", "ModelId", "gemini-3.8-flash"),
              useLlama,
              useLlama ? (!llamaEndpoint.empty() && llamaEndpoint != "http://localhost:11434/v1"
                          ? llamaEndpoint
                          : config.get("Llama", "Endpoint", "http://localhost:11434/v1"))
                       : llamaEndpoint,
              useLlama ? config.get("Llama", "Timeout Seconds", 180L)
                       : config.get("Gemini", "Timeout Seconds", 180L)) { 
}

std::string AgentExecutor::collectExistingCode(const std::filesystem::path& projectRoot) const {
    std::string codeContext;
    std::filesystem::path srcPath = projectRoot / "src";
    std::filesystem::path incPath = projectRoot / "include";

    auto scanDir = [&](const std::filesystem::path& dir) {
        if (std::filesystem::exists(dir)) {
            try {
                for (auto it = std::filesystem::recursive_directory_iterator(dir);
                     it != std::filesystem::recursive_directory_iterator(); ++it) {
                    if (it->is_directory()) {
                        std::string fn = it->path().filename().string();
                        if (!fn.empty() && fn[0] == '.') {
                            it.disable_recursion_pending();
                            continue;
                        }
                    }
                    if (it->is_regular_file()) {
                        bool in_hidden = false;
                        for (const auto& part : it->path()) {
                            std::string s = part.string();
                            if (!s.empty() && s[0] == '.' && s != "." && s != "..") {
                                in_hidden = true;
                                break;
                            }
                        }
                        if (in_hidden) continue;

                        std::string relPath = std::filesystem::relative(it->path(), projectRoot).string();
                        std::ifstream file(it->path());
                        if (file.is_open()) {
                            std::string fileContent;
                            std::string line;
                            while (std::getline(file, line)) {
                                fileContent += line;
                                fileContent += '\n';
                            }
                            codeContext += "=== DATEI: " + relPath + " ===\n";
                            codeContext += fileContent + "\n\n";
                        }
                    }
                }
            } catch (...) {}
        }
    };

    scanDir(incPath);
    scanDir(srcPath);

    std::filesystem::path mfPath = projectRoot / "Makefile";
    if (std::filesystem::exists(mfPath)) {
        std::ifstream file(mfPath);
        if (file.is_open()) {
            std::string fileContent;
            std::string line;
            while (std::getline(file, line)) {
                fileContent += line;
                fileContent += '\n';
            }
            codeContext += "=== DATEI: Makefile ===\n" + fileContent + "\n\n";
        }
    } else {
        std::filesystem::path mfLower = projectRoot / "makefile";
        if (std::filesystem::exists(mfLower)) {
            std::ifstream file(mfLower);
            if (file.is_open()) {
                std::string fileContent;
                std::string line;
                while (std::getline(file, line)) {
                    fileContent += line;
                    fileContent += '\n';
                }
                codeContext += "=== DATEI: makefile ===\n" + fileContent + "\n\n";
            }
        }
    }

    return codeContext;
}

std::string AgentExecutor::loadRolePrompt(const std::string& roleKey, const std::string& defaultPrompt) {
    std::string mappedRole = roleKey;
    if (roleKey == "Architect" || roleKey == "architect") {
        mappedRole = "Manager";
    } else if (roleKey == "Developer" || roleKey == "dev" || roleKey == "developer") {
        mappedRole = "Developer";
    } else if (roleKey == "Tester" || roleKey == "qa" || roleKey == "test" || roleKey == "tester") {
        mappedRole = "Tester";
    } else if (roleKey == "DocGenerator" || roleKey == "Documenter" || roleKey == "doc" || roleKey == "docs") {
        mappedRole = "DocGenerator";
    } else if (roleKey == "Task" || roleKey == "task" || roleKey == "TaskExecutor") {
        mappedRole = "Task";
    }

    std::string content = roleManager_.getRoleContent(mappedRole);
    if (!content.empty()) {
        return content;
    }
    return defaultPrompt;
}

AgentResult AgentExecutor::runAgent(const std::string& roleKey, const std::string& taskOrInput, const std::string& logFileName) {
    AgentResult result;
    std::string defaultName = roleKey;
    
    if (roleKey == "Manager" || roleKey == "Architect" || roleKey == "architect") {
        defaultName = "Architekt";
    } else if (roleKey == "Developer" || roleKey == "dev" || roleKey == "developer") {
        defaultName = "Entwickler";
    } else if (roleKey == "Tester" || roleKey == "qa" || roleKey == "test" || roleKey == "tester") {
        defaultName = "QA & Security Engineer";
    } else if (roleKey == "DocGenerator" || roleKey == "Documenter" || roleKey == "doc" || roleKey == "docs") {
        defaultName = "Technischer Redakteur";
    } else if (roleKey == "Task" || roleKey == "task" || roleKey == "TaskExecutor") {
        defaultName = "TaskExecutor";
    }
    
    std::string defaultSystemPrompt = "Du bist ein kompetenter KI-Assistent für dieses Software-Projekt.";
    std::string systemPrompt = loadRolePrompt(roleKey, defaultSystemPrompt);
    
    core::LogManager::getInstance().log(std::string(_("[*] Lade Rolle: ")) + defaultName + _(" (aus config/roles/role_") + roleKey + ".conf)\n");
    core::LogManager::getInstance().log(std::string(_("[*] Sende Aufgabe an Agenten (")) + roleKey + _(")...\n"));
    
    try {
        result.rawResponse = client_.generateContent(taskOrInput, systemPrompt);
        result.success = !result.rawResponse.empty();
        if (result.success && !logFileName.empty()) {
            saveLog(logFileName, result.rawResponse);
        }
    } catch (const std::exception& e) {
        core::LogManager::getInstance().log(std::string(_("\n[!] Fehler bei Agenten-Ausführung (")) + roleKey + "): " + e.what() + "\n");
        result.success = false;
        result.rawResponse = e.what();
    }
    return result;
}

std::string AgentExecutor::formatPrompt(std::string tmpl, const std::map<std::string, std::string>& variables) const {
    for (const auto& [key, val] : variables) {
        std::string placeholder = "[" + key + "]";
        size_t pos = 0;
        while ((pos = tmpl.find(placeholder, pos)) != std::string::npos) {
            tmpl.replace(pos, placeholder.length(), val);
            pos += val.length();
        }
    }
    return tmpl;
}

std::string AgentExecutor::findLatestArtifact(const std::filesystem::path& docsDir, const std::string& prefix) const {
    if (!std::filesystem::exists(docsDir)) return "";

    std::filesystem::path exactPath = docsDir / prefix;
    if (std::filesystem::exists(exactPath) && std::filesystem::is_regular_file(exactPath)) {
        std::ifstream ifs(exactPath);
        if (ifs.is_open()) {
            std::string content;
            std::string line;
            while (std::getline(ifs, line)) {
                content += line;
                content += '\n';
            }
            return content;
        }
    }

    std::filesystem::path latestFile;
    auto latestTime = std::filesystem::file_time_type::min();
    bool found = false;

    for (const auto& entry : std::filesystem::directory_iterator(docsDir)) {
        if (entry.is_regular_file()) {
            std::string filename = entry.path().filename().string();
            std::string stem = entry.path().stem().string();
            if (filename == prefix || stem == prefix) {
                auto ftime = std::filesystem::last_write_time(entry);
                if (!found || ftime > latestTime) {
                    latestTime = ftime;
                    latestFile = entry.path();
                    found = true;
                }
            }
        }
    }

    if (!found) return "";

    std::ifstream ifs(latestFile);
    if (!ifs.is_open()) return "";
    std::string content;
    std::string line;
    while (std::getline(ifs, line)) {
        content += line;
        content += '\n';
    }
    return content;
}

std::string AgentExecutor::markdownToHtml(const std::string& md) const {
    std::string html;
    std::istringstream stream(md);
    std::string line;
    bool inList = false;
    bool inCodeBlock = false;
    
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        
        if (line.rfind("```", 0) == 0) {
            if (inCodeBlock) {
                html += "</code></pre>\n";
                inCodeBlock = false;
            } else {
                if (inList) { html += "</ul>\n"; inList = false; }
                html += "<pre style=\"background-color: #f8f9fa; border: 1px solid #dcdcde; border-radius: 4px; padding: 12px; font-family: Consolas, monospace; font-size: 9pt;\"><code>";
                inCodeBlock = true;
            }
            continue;
        }
        
        if (inCodeBlock) {
            for (char c : line) {
                if (c == '&') html += "&amp;";
                else if (c == '<') html += "&lt;";
                else if (c == '>') html += "&gt;";
                else html += c;
            }
            html += "\n";
            continue;
        }
        
        if (line.rfind("# ", 0) == 0) {
            if (inList) { html += "</ul>\n"; inList = false; }
            html += "<h1>" + line.substr(2) + "</h1>\n";
        } else if (line.rfind("## ", 0) == 0) {
            if (inList) { html += "</ul>\n"; inList = false; }
            html += "<h2>" + line.substr(3) + "</h2>\n";
        } else if (line.rfind("### ", 0) == 0) {
            if (inList) { html += "</ul>\n"; inList = false; }
            html += "<h3>" + line.substr(4) + "</h3>\n";
        } else if (line.rfind("* ", 0) == 0 || line.rfind("- ", 0) == 0) {
            if (!inList) { html += "<ul>\n"; inList = true; }
            html += "<li>" + line.substr(2) + "</li>\n";
        } else {
            if (inList) { html += "</ul>\n"; inList = false; }
            if (!line.empty()) {
                html += "<p>" + line + "</p>\n";
            }
        }
    }
    if (inList) html += "</ul>\n";
    if (inCodeBlock) html += "</code></pre>\n";
    return html;
}

bool AgentExecutor::generateFinalReport(const std::filesystem::path& projectRoot, const std::string& existingCode) {
    std::filesystem::path docsDir = projectRoot / "docs";
    std::error_code ec;
    std::filesystem::create_directories(docsDir, ec);
    if (ec) return false;
    
    std::string projectName = projectRoot.filename().string();
    if (projectName.empty()) projectName = "Projekt";
    
    auto readArtifactContent = [this, &docsDir, &projectRoot](const std::string& configRel, const std::string& nameFallback) -> std::string {
        std::filesystem::path configuredPath = projectRoot / configRel;
        if (std::filesystem::exists(configuredPath) && std::filesystem::is_regular_file(configuredPath)) {
            std::ifstream ifs(configuredPath);
            if (ifs.is_open()) {
                std::string content;
                std::string line;
                while (std::getline(ifs, line)) {
                    content += line;
                    content += '\n';
                }
                return content;
            }
        }
        std::string found = findLatestArtifact(docsDir, nameFallback);
        if (!found.empty()) return found;
        std::filesystem::path altPath = docsDir / std::filesystem::path(configRel).filename();
        if (std::filesystem::exists(altPath) && std::filesystem::is_regular_file(altPath)) {
            std::ifstream ifs(altPath);
            if (ifs.is_open()) {
                std::string content;
                std::string line;
                while (std::getline(ifs, line)) {
                    content += line;
                    content += '\n';
                }
                return content;
            }
        }
        return "";
    };

    std::string artManagerRel = config_.get("Commands", "ArtManager", "docs/manager_concept.md");
    std::string artDevRel = config_.get("Commands", "ArtDeveloper", "docs/developer_concept.md");
    std::string artTestRel = config_.get("Commands", "ArtTest", "docs/test_concept.md");
    std::string artDocRel = config_.get("Commands", "ArtDoc", "docs/documentation.pdf");

    std::string managerConcept = readArtifactContent(artManagerRel, "manager_concept");
    if (managerConcept.empty()) managerConcept = readArtifactContent(artManagerRel, "manager_konzept");

    std::string developerCode = readArtifactContent(artDevRel, "developer_concept");
    if (developerCode.empty()) developerCode = readArtifactContent(artDevRel, "developer_code");

    std::string testerReport = readArtifactContent(artTestRel, "test_concept");
    if (testerReport.empty()) testerReport = readArtifactContent(artTestRel, "tester_report");
    
    std::string defaultSystemPrompt = "Du bist ein erfahrener technischer Redakteur. Erstelle eine professionelle Projektdokumentation.";
    std::string rawSystemPrompt = loadRolePrompt("DocGenerator", defaultSystemPrompt);
    std::map<std::string, std::string> sysVars = {{"project_name", projectName}};
    std::string systemPrompt = formatPrompt(rawSystemPrompt, sysVars);
    
    std::string codeSection = existingCode;
    if (codeSection.empty()) {
        codeSection = collectExistingCode(projectRoot);
    }

    std::string userPrompt = "Du bist ein technischer Redakteur. Erstelle nun basierend auf folgenden Projektartefakten und dem realen Quellcode einen vollständigen, professionellen technischen Dokumentationsbericht im Markdown-Format für das Projekt " + projectName + " bis auf Codelevel.\n\n"
                             "=== ARCHITEKTUR-KONZEPT ===\n" + (managerConcept.empty() ? "(Kein Konzept gefunden)" : managerConcept) + "\n\n"
                             "=== IMPLEMENTIERUNGS-DETAILS ===\n" + (developerCode.empty() ? "(Kein Konzept/Details gefunden)" : developerCode) + "\n\n"
                             "=== TEST- UND AUDITBERICHT ===\n" + (testerReport.empty() ? "(Kein Testbericht gefunden)" : testerReport) + "\n\n"
                             "=== BESTEHENDER CODE ===\n" + (codeSection.empty() ? "(Kein Quellcode gefunden)" : codeSection) + "\n\n"
                             "WICHTIG: Nutze den bestehenden Code, um präzise Details auf Codeebene zu dokumentieren und Halluzinationen zu verhindern. Antworte ausschließlich mit dem vollständigen technischen Bericht in Markdown. Keine Begrüßungsfloskeln.";
                             
    core::LogManager::getInstance().log(_("[*] Starte DocGenerator-Agenten über zentralen AgentExecutor (mit Code-Kontext)...\n"));
    std::string aiReportMarkdown = client_.generateContent(userPrompt, systemPrompt);
    
    if (aiReportMarkdown.empty()) return false;
    
    std::filesystem::path targetRel(artDocRel);
    std::filesystem::path targetFile = targetRel.is_absolute() ? targetRel : (projectRoot / targetRel);
    std::error_code ecTarget;
    std::filesystem::create_directories(targetFile.parent_path(), ecTarget);
    if (ecTarget) return false;
    
    auto now = std::chrono::system_clock::now();
    std::time_t now_c = std::chrono::system_clock::to_time_t(now);
    std::stringstream dateStream;
    dateStream << std::put_time(std::localtime(&now_c), "%Y-%m-%d %H:%M:%S");

    std::string htmlContent;
    htmlContent += "<html xmlns:o=\"urn:schemas-microsoft-com:office:office\" xmlns:w=\"urn:schemas-microsoft-com:office:word\" xmlns=\"http://www.w3.org/TR/REC-html40\">\n<head>\n";
    htmlContent += "<meta charset='utf-8'>\n<title>Projektdokumentation: " + projectName + "</title>\n";
    htmlContent += "<style>\n";
    htmlContent += "body { font-family: 'Segoe UI', Arial, sans-serif; line-height: 1.6; color: #222; margin: 40px; }\n";
    htmlContent += "h1 { color: #003366; border-bottom: 2px solid #003366; padding-bottom: 5px; margin-top: 30px; }\n";
    htmlContent += "h2 { color: #004080; margin-top: 25px; }\n";
    htmlContent += "h3 { color: #333333; margin-top: 20px; }\n";
    htmlContent += "p { margin-bottom: 12px; }\n";
    htmlContent += ".meta { color: #666; font-style: italic; margin-bottom: 30px; }\n";
    htmlContent += "</style>\n</head>\n<body>\n";
    htmlContent += "<h1>Projektdokumentation: " + projectName + "</h1>\n";
    htmlContent += "<div class=\"meta\">Erstellt am " + dateStream.str() + "</div>\n";
    htmlContent += markdownToHtml(aiReportMarkdown);
    htmlContent += "</body>\n</html>\n";

    std::string ext = targetFile.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    if (ext == ".md" || ext == ".txt") {
        std::ofstream ofs(targetFile);
        if (!ofs.is_open()) return false;
        ofs << aiReportMarkdown;
        ofs.close();
    } else if (ext == ".pdf") {
        std::filesystem::path tempHtml = targetFile;
        tempHtml.replace_extension(".html");
        std::ofstream ofs(tempHtml);
        if (ofs.is_open()) {
            ofs << htmlContent;
            ofs.close();
        }

        bool converted = false;
        if (std::system("which wkhtmltopdf >/dev/null 2>&1") == 0) {
            std::string cmd = "wkhtmltopdf \"" + tempHtml.string() + "\" \"" + targetFile.string() + "\" >/dev/null 2>&1";
            if (std::system(cmd.c_str()) == 0 && std::filesystem::exists(targetFile)) {
                converted = true;
            }
        } else if (std::system("which weasyprint >/dev/null 2>&1") == 0) {
            std::string cmd = "weasyprint \"" + tempHtml.string() + "\" \"" + targetFile.string() + "\" >/dev/null 2>&1";
            if (std::system(cmd.c_str()) == 0 && std::filesystem::exists(targetFile)) {
                converted = true;
            }
        } else if (std::system("which pandoc >/dev/null 2>&1") == 0) {
            std::string cmd = "pandoc \"" + tempHtml.string() + "\" -o \"" + targetFile.string() + "\" >/dev/null 2>&1";
            if (std::system(cmd.c_str()) == 0 && std::filesystem::exists(targetFile)) {
                converted = true;
            }
        } else if (std::system("which soffice >/dev/null 2>&1") == 0) {
            std::string cmd = "soffice --headless --convert-to pdf \"" + tempHtml.string() + "\" --outdir \"" + targetFile.parent_path().string() + "\" >/dev/null 2>&1";
            if (std::system(cmd.c_str()) == 0 && std::filesystem::exists(targetFile)) {
                converted = true;
            }
        }

        if (converted) {
            std::error_code ecRem;
            std::filesystem::remove(tempHtml, ecRem);
        } else {
            std::error_code ecRen;
            std::filesystem::rename(tempHtml, targetFile, ecRen);
            if (ecRen) {
                std::ofstream ofsPdf(targetFile);
                if (!ofsPdf.is_open()) return false;
                ofsPdf << htmlContent;
                ofsPdf.close();
            }
        }
    } else {
        std::ofstream ofs(targetFile);
        if (!ofs.is_open()) return false;
        ofs << htmlContent;
        ofs.close();
    }
    
    core::LogManager::getInstance().log(std::string(_("[*] Finale Projektdokumentation erfolgreich erstellt: \"")) + targetFile.string() + "\"\n");
    return true;
}

void AgentExecutor::saveLog(const std::string& logFileName, const std::string& content) {
    std::string logDir = projectDir_ + "/logs";
    std::error_code ec;
    std::filesystem::create_directories(logDir, ec);
    std::string filepath = logDir + "/" + logFileName;
    std::ofstream outFile(filepath);
    if (outFile.is_open()) {
        outFile << content;
        outFile.close();
        core::LogManager::getInstance().log(std::string(_("[*] Agenten-Log gespeichert unter: ")) + filepath + "\n");
    }
}

bool AgentExecutor::extractAndSaveXmlFiles(const std::string& response) {
    FileExtractor extractor("<file", "</file>", "<![CDATA[", "]]>");
    auto extractedFiles = extractor.extract(response);
    
    int extractedCount = 0;
    for (const auto& file : extractedFiles) {
        std::string filePath = file.path;
        if (filePath == "makefile") {
            filePath = "Makefile";
        }

        // Sicherstellen, dass keine Dateien in versteckten Ordnern (.orchestrator, .git, etc.) erstellt werden
        std::filesystem::path checkPath(filePath);
        bool in_hidden_folder = false;
        for (const auto& part : checkPath) {
            std::string s = part.string();
            if (!s.empty() && s[0] == '.' && s != "." && s != ".." && s != checkPath.filename().string()) {
                in_hidden_folder = true;
                break;
            }
        }
        if (in_hidden_folder) {
            core::LogManager::getInstance().logWarning(
                std::string(_("Erstellung von Datei in verstecktem Ordner abgelehnt: ")) + filePath
            );
            continue;
        }

        std::filesystem::path p(filePath);
        std::string filename = p.filename().string();
        std::string lowerFilename = filename;
        std::transform(lowerFilename.begin(), lowerFilename.end(), lowerFilename.begin(), ::tolower);
        std::string lowerPath = filePath;
        std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::tolower);

        if (lowerFilename == "00_projekt_requirements.txt" ||
            lowerPath.find("00_projekt_requirements.txt") != std::string::npos ||
            (lowerFilename.find("00_") != std::string::npos && lowerFilename.find("requirement") != std::string::npos) ||
            (lowerPath.find("00_") != std::string::npos && lowerPath.find("requirement") != std::string::npos)) {
            
            std::string configuredReq = config_.get("Commands", "ArtRequirements", "docs/requirements.txt");
            core::LogManager::getInstance().logWarning(
                std::string(_("Unerwünschte Anforderungsdatei '")) + filePath + _("' abgefangen. Automatische Umleitung auf: ") + configuredReq
            );
            filePath = configuredReq;
        }
        
        if (!file.content.empty()) {
            saveProjectFile(filePath, file.content);
            extractedCount++;
        }
    }
    
    if (extractedCount == 0) {
        core::LogManager::getInstance().log(_("[!] Hinweis: Keine <file path=...> XML-Tags im Response gefunden.\n"));
        return false;
    }
    
    core::LogManager::getInstance().log("[*] " + std::to_string(extractedCount) + _(" Projektdateien erfolgreich via XML im Zielverzeichnis aktualisiert!\n"));
    return true;
}

void AgentExecutor::saveProjectFile(const std::string& relativePath, const std::string& content) {
    // Schutz gegen versteckte Ordner (wie .orchestrator, .git, etc.)
    std::filesystem::path checkPath(relativePath);
    for (const auto& part : checkPath) {
        std::string s = part.string();
        if (!s.empty() && s[0] == '.' && s != "." && s != ".." && s != checkPath.filename().string()) {
            core::LogManager::getInstance().logWarning(
                std::string(_("saveProjectFile ignoriert Datei in verstecktem Ordner: ")) + relativePath
            );
            return;
        }
    }

    std::string fullPath = projectDir_ + "/" + relativePath;
    size_t lastSlash = fullPath.find_last_of('/');
    if (lastSlash != std::string::npos) {
        std::string dirPath = fullPath.substr(0, lastSlash);
        std::string cmd = "mkdir -p \"" + dirPath + "\"";
        std::system(cmd.c_str());
    }
    
    std::ofstream outFile(fullPath);
    if (outFile.is_open()) {
        outFile << content;
        outFile.close();
        core::LogManager::getInstance().log(std::string(_("[*] Projektdatei erfolgreich erstellt: ")) + fullPath + "\n");
    } else {
        core::LogManager::getInstance().log(std::string(_("[!] Fehler beim Erstellen der Datei: ")) + fullPath + "\n");
    }
}

std::string AgentExecutor::getCurrentTimestamp() const {
    auto now = std::chrono::system_clock::now();
    std::time_t now_c = std::chrono::system_clock::to_time_t(now);
    std::stringstream ss;
    ss << std::put_time(std::localtime(&now_c), "%Y%m%d_%H%M%S");
    return ss.str();
}

void AgentExecutor::createBackup(const std::string& timestamp) const {
    std::filesystem::path bckDir = std::filesystem::path(projectDir_) / ".orchestrator" / "bck" / timestamp;
    std::error_code ec;
    std::filesystem::create_directories(bckDir / "src", ec);
    std::filesystem::create_directories(bckDir / "include", ec);
    
    std::filesystem::path srcPath = std::filesystem::path(projectDir_) / "src";
    std::filesystem::path incPath = std::filesystem::path(projectDir_) / "include";
    
    if (std::filesystem::exists(srcPath)) {
        std::filesystem::copy(srcPath, bckDir / "src", std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    }
    if (std::filesystem::exists(incPath)) {
        std::filesystem::copy(incPath, bckDir / "include", std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    }

    std::filesystem::path mfPath = std::filesystem::path(projectDir_) / "Makefile";
    if (std::filesystem::exists(mfPath)) {
        std::filesystem::copy_file(mfPath, bckDir / "Makefile", std::filesystem::copy_options::overwrite_existing, ec);
    } else {
        std::filesystem::path mfLower = std::filesystem::path(projectDir_) / "makefile";
        if (std::filesystem::exists(mfLower)) {
            std::filesystem::copy_file(mfLower, bckDir / "Makefile", std::filesystem::copy_options::overwrite_existing, ec);
        }
    }

    core::LogManager::getInstance().log(std::string(_("[*] Backup (Checkpoint ")) + timestamp + _(") im Projektordner erstellt.\n"));
}

std::string AgentExecutor::createBaseline(const std::string& baselineName) const {
    std::string cleanName;
    for (char c : baselineName) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-') {
            cleanName += c;
        } else if (std::isspace(static_cast<unsigned char>(c))) {
            cleanName += '_';
        }
    }
    if (cleanName.empty()) {
        cleanName = "Baseline";
    }

    std::string timestamp = getCurrentTimestamp() + "_" + cleanName;
    createBackup(timestamp);
    appendRequirement(timestamp, "Baseline erstellt: " + baselineName);
    return timestamp;
}

void AgentExecutor::rollback(const std::string& timestamp) const {
    std::filesystem::path bckDir = std::filesystem::path(projectDir_) / ".orchestrator" / "bck" / timestamp;
    if (!std::filesystem::exists(bckDir)) {
        core::LogManager::getInstance().logWarning(std::string(_("[!] Rollback-Fehler: Checkpoint-Ordner ")) + bckDir.string() + _(" existiert nicht.\n"));
        return;
    }

    auto moveToTrash = [](const std::filesystem::path& p) {
        if (std::filesystem::exists(p)) {
            try {
                auto gfile = Gio::File::create_for_path(p.string());
                if (gfile && gfile->query_exists()) {
                    gfile->trash();
                    return;
                }
            } catch (const Glib::Error& ge) {
                core::LogManager::getInstance().logWarning(
                    std::string(_("Konnte ")) + p.string() + _(" nicht in Papierkorb verschieben: ") + ge.what() + "\n"
                );
            } catch (const std::exception& e) {
                core::LogManager::getInstance().logWarning(
                    std::string(_("Konnte ")) + p.string() + _(" nicht in Papierkorb verschieben: ") + std::string(e.what()) + "\n"
                );
            }
            std::error_code ec;
            std::filesystem::remove_all(p, ec);
        }
    };

    std::error_code ec;
    std::filesystem::path srcPath = std::filesystem::path(projectDir_) / "src";
    std::filesystem::path incPath = std::filesystem::path(projectDir_) / "include";

    if (std::filesystem::exists(bckDir / "src")) {
        moveToTrash(srcPath);
        std::filesystem::create_directories(srcPath, ec);
        std::filesystem::copy(bckDir / "src", srcPath, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    }

    if (std::filesystem::exists(bckDir / "include")) {
        moveToTrash(incPath);
        std::filesystem::create_directories(incPath, ec);
        std::filesystem::copy(bckDir / "include", incPath, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    }

    if (std::filesystem::exists(bckDir / "Makefile")) {
        std::filesystem::path mfPath = std::filesystem::path(projectDir_) / "Makefile";
        moveToTrash(mfPath);
        std::filesystem::copy_file(bckDir / "Makefile", mfPath, std::filesystem::copy_options::overwrite_existing, ec);
    }

    core::LogManager::getInstance().log(std::string(_("[!] Rollback durchgeführt. Ursprünglicher Zustand aus Checkpoint ")) + timestamp + _(" wiederhergestellt.\n"));
}

BuildResult AgentExecutor::executeBuildWithCapture(const std::string& buildCommand) const {
    BuildResult result;
    core::LogManager::getInstance().log(std::string(_("[*] Starte Build-Befehl (mit Output-Capture): ")) + buildCommand + "\n");

    std::string fullCmd;
    if (!projectDir_.empty()) {
        fullCmd = "cd \"" + projectDir_ + "\" && (" + buildCommand + ") 2>&1";
    } else {
        fullCmd = "(" + buildCommand + ") 2>&1";
    }

    FILE* pipe = popen(fullCmd.c_str(), "r");
    if (!pipe) {
        result.success = false;
        result.exitCode = -1;
        result.output = "[Fehler: popen() Aufruf fehlgeschlagen]";
        return result;
    }

    char buffer[512];
    std::string captured;
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        captured += buffer;
        core::LogManager::getInstance().log(buffer);
    }

    int pcloseStatus = pclose(pipe);
    if (WIFEXITED(pcloseStatus)) {
        result.exitCode = WEXITSTATUS(pcloseStatus);
    } else {
        result.exitCode = -1;
    }

    result.success = (result.exitCode == 0);
    result.output = std::move(captured);
    return result;
}

bool AgentExecutor::runBuild(const std::string& buildCommand) const {
    return executeBuildWithCapture(buildCommand).success;
}

void AgentExecutor::appendRequirement(const std::string& timestamp, const std::string& taskDescription) const {
    std::filesystem::path reqFile = std::filesystem::path(projectDir_) / ".orchestrator" / "requirements.txt";
    std::ofstream ofs(reqFile, std::ios::app);
    if (ofs.is_open()) {
        ofs << "[" << timestamp << "] " << taskDescription << "\n";
        ofs.close();
        core::LogManager::getInstance().log(_("[*] Task in orchestrator/requirements.txt dokumentiert.\n"));
    }
}

std::string AgentExecutor::createBackupBeforeChange() const {
    std::string timestamp = getCurrentTimestamp();
    createBackup(timestamp);
    return timestamp;
}

bool AgentExecutor::finalizeOrRollback(const std::string& timestamp, const std::string& taskDescription,
                                      const std::string& buildCommand, std::string* capturedOutput,
                                      bool autoRollback) const {
    BuildResult res = executeBuildWithCapture(buildCommand);
    if (capturedOutput) {
        *capturedOutput = res.output;
    }

    if (res.success) {
        core::LogManager::getInstance().log(_("[*] Build erfolgreich! Task-Zyklus abgeschlossen.\n"));
        appendRequirement(timestamp, taskDescription);
        return true;
    } else {
        if (autoRollback) {
            core::LogManager::getInstance().log(std::string(_("[!] Build fehlgeschlagen (Exit-Code: ")) + std::to_string(res.exitCode) + _(")! Starte automatischen Rollback...\n"));
            rollback(timestamp);
        } else {
            core::LogManager::getInstance().log(std::string(_("[!] Build fehlgeschlagen (Exit-Code: ")) + std::to_string(res.exitCode) + _(")! Kein automatischer Rollback durchgeführt. Ergebnisse bleiben erhalten. Ein Rollback kann bei Bedarf manuell durchgeführt werden (Sicherungspunkt: ") + timestamp + ").\n");
        }
        return false;
    }
}

bool AgentExecutor::executeSafeTaskCycle(const std::string& taskText, const std::string& buildCommand) {
    std::string timestamp = createBackupBeforeChange();
    return finalizeOrRollback(timestamp, taskText, buildCommand);
}
