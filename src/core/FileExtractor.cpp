/**
 * @file FileExtractor.cpp
 * @brief Robuster, zeilenbasierter Extraktor für KI-Rückgabestreams und Code-Blöcke.
 * @author Gerhard Dickmeis
 * @date 2026-11-15
 */
#include "core/FileExtractor.hpp"
#include <cctype>
#include <string_view>
#include <algorithm>
#include <sstream>

namespace {

/**
 * @brief Hilfsfunktion zum horizontalen Trimmen von Whitespaces (Leerzeichen und Tabs).
 */
std::string trim(std::string_view sv) {
    size_t first = sv.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return "";
    size_t last = sv.find_last_not_of(" \t\r\n");
    return std::string(sv.substr(first, last - first + 1));
}

/**
 * @brief Teilt einen Gesamt-String zeilenweise auf und entfernt Wagenrückläufe (\r).
 */
std::vector<std::string> splitIntoLines(const std::string& text) {
    std::vector<std::string> lines;
    std::string line;
    for (char ch : text) {
        if (ch == '\n') {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            lines.push_back(std::move(line));
            line.clear();
        } else {
            line += ch;
        }
    }
    if (!line.empty()) {
        if (line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(std::move(line));
    }
    return lines;
}

/**
 * @brief Prüft, ob ein extrahierter Pfad ein ungültiger Dummy- oder Platzhalter-Pfad ist.
 */
bool isPlaceholderOrInvalidPath(std::string_view path) {
    if (path.empty()) return true;

    // Ungültige Zeichen in Dateipfaden
    for (char c : path) {
        if (c == '"' || c == '\'' || c == '<' || c == '>' || c == '*' || c == '?' || c == '|' || c == '\\') {
            return true;
        }
    }

    std::string lower(path);
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);

    // Typische Platzhalter aus Prompts und Templates ignorieren
    if (lower.find("relativer/pfad") != std::string::npos ||
        lower.find("path/to") != std::string::npos ||
        lower.find("exakter/relativer") != std::string::npos ||
        lower.find("deine/datei") != std::string::npos ||
        lower.find("pfad/zu") != std::string::npos ||
        lower == "..." ||
        lower == "beispiel.cpp") {
        return true;
    }

    return false;
}

/**
 * @brief Bereinigt Anführungszeichen und Backslashes an Anfang und Ende eines Pfades.
 */
std::string sanitizePath(std::string path) {
    size_t start = 0;
    while (start < path.size() && (std::isspace(static_cast<unsigned char>(path[start])) ||
                                  path[start] == '"' || path[start] == '\'' || path[start] == '\\')) {
        ++start;
    }
    size_t end = path.size();
    while (end > start && (std::isspace(static_cast<unsigned char>(path[end - 1])) ||
                           path[end - 1] == '"' || path[end - 1] == '\'' || path[end - 1] == '\\')) {
        --end;
    }
    return path.substr(start, end - start);
}

/**
 * @brief Universeller Attribut-Scanner für XML-Tags mit robuster Escape- und Quote-Behandlung.
 */
std::string extractAttribute(std::string_view tag, std::string_view attrName) {
    size_t pos = 0;
    while (pos < tag.size()) {
        pos = tag.find(attrName, pos);
        if (pos == std::string_view::npos) {
            return "";
        }

        // Sicherstellen, dass attrName ein eigenständiger Attributname ist
        if (pos > 0 && !std::isspace(static_cast<unsigned char>(tag[pos - 1]))) {
            pos += attrName.size();
            continue;
        }

        size_t cursor = pos + attrName.size();
        while (cursor < tag.size() && std::isspace(static_cast<unsigned char>(tag[cursor]))) {
            ++cursor;
        }

        if (cursor >= tag.size() || tag[cursor] != '=') {
            pos = cursor;
            continue;
        }

        cursor++; // '=' überspringen
        while (cursor < tag.size() && std::isspace(static_cast<unsigned char>(tag[cursor]))) {
            ++cursor;
        }

        if (cursor >= tag.size()) {
            return "";
        }

        // Maskierte Quotes tolerieren
        if (tag[cursor] == '\\' && cursor + 1 < tag.size() && (tag[cursor + 1] == '"' || tag[cursor + 1] == '\'')) {
            cursor++;
        }

        char quote = tag[cursor];
        if (quote == '"' || quote == '\'') {
            size_t valStart = cursor + 1;
            size_t valEnd = valStart;
            while (valEnd < tag.size()) {
                if (tag[valEnd] == quote && (valEnd == 0 || tag[valEnd - 1] != '\\')) {
                    break;
                }
                ++valEnd;
            }
            if (valEnd >= tag.size()) {
                return "";
            }
            return sanitizePath(std::string(tag.substr(valStart, valEnd - valStart)));
        } else {
            size_t valStart = cursor;
            size_t valEnd = valStart;
            while (valEnd < tag.size() &&
                   !std::isspace(static_cast<unsigned char>(tag[valEnd])) &&
                   tag[valEnd] != '>') {
                ++valEnd;
            }
            return sanitizePath(std::string(tag.substr(valStart, valEnd - valStart)));
        }
    }
    return "";
}

/**
 * @brief Extrahiert den reinen Textinhalt eines Elements <tag>...</tag> aus einer Zeile.
 */
std::string extractTagContent(std::string_view source, std::string_view openTag, std::string_view closeTag) {
    size_t start = source.find(openTag);
    if (start == std::string_view::npos) {
        return "";
    }
    start += openTag.size();

    size_t end = source.find(closeTag, start);
    if (end == std::string_view::npos) {
        return "";
    }

    std::string_view content = source.substr(start, end - start);
    return trim(content);
}

} // anonymer Namespace

/**
 * @brief Konstruktor für FileExtractor mit konfigurierbaren Tags und CDATA-Begrenzern.
 * @param startTagPrefix Präfix des öffnenden XML-Tags (z. B. "<file").
 * @param endTag Schließendes XML-Tag (z. B. "</file>").
 * @param cdataStart Startbegrenzer des CDATA-Blocks (z. B. "<![CDATA[").
 * @param cdataEnd Endbegrenzer des CDATA-Blocks (z. B. "]]>").
 */
FileExtractor::FileExtractor(std::string startTagPrefix,
                           std::string endTag,
                           std::string cdataStart,
                           std::string cdataEnd)
    : startTagPrefix_(std::move(startTagPrefix)),
      endTag_(std::move(endTag)),
      cdataStart_(std::move(cdataStart)),
      cdataEnd_(std::move(cdataEnd)) {
}

/**
 * @brief Setzt die zu verwendenden öffnenden und schließenden XML-Tags.
 * @param startTagPrefix Präfix des öffnenden Tags.
 * @param endTag Vollständiges schließendes Tag.
 */
void FileExtractor::setTags(const std::string& startTagPrefix, const std::string& endTag) {
    startTagPrefix_ = startTagPrefix;
    endTag_ = endTag;
}

/**
 * @brief Setzt die Begrenzungsmarkierungen für CDATA-Blöcke.
 * @param cdataStart Start-Marker für CDATA.
 * @param cdataEnd End-Marker für CDATA.
 */
void FileExtractor::setCdataMarkers(const std::string& cdataStart, const std::string& cdataEnd) {
    cdataStart_ = cdataStart;
    cdataEnd_ = cdataEnd;
}

/**
 * @brief Entfernt führende und nachfolgende Leerzeichen und Tabs horizontal.
 * @param str Eingabe-String.
 * @return Bereinigter String ohne umgebende Whitespaces.
 */
std::string FileExtractor::trimHorizontal(const std::string& str) {
    return trim(str);
}

/**
 * @brief Parst das path-Attribut aus einer XML-Tag-Zeile.
 * @param tagLine Zeile, die das XML-Tag mit Attributen enthält.
 * @return Extrahierter und bereinigter Dateipfad oder leerer String bei Misserfolg.
 */
std::string FileExtractor::parsePathAttribute(const std::string& tagLine) {
    return extractAttribute(tagLine, "path");
}

/**
 * @brief Extrahiert alle durch Dateitags und CDATA umschlossenen Dateien aus einer Antwort.
 * @param response Die vollständige Antwort der KI als String.
 * @return Liste der erfolgreich extrahierten Dateien mit relativem Pfad und Dateiinhalt.
 */
std::vector<ExtractedFile> FileExtractor::extract(const std::string& response) const {
    std::vector<ExtractedFile> results;

    const std::string startPrefix = startTagPrefix_.empty() ? "<file" : startTagPrefix_;
    const std::string endTagStr   = endTag_.empty() ? "</file>" : endTag_;
    const std::string cdStart     = cdataStart_.empty() ? "<![CDATA[" : cdataStart_;
    const std::string cdEnd       = cdataEnd_.empty() ? "]]>" : cdataEnd_;
    const std::string combinedEnd = cdEnd + endTagStr;

    const std::vector<std::string> lines = splitIntoLines(response);

    enum class State {
        SEARCH_HEADER,
        AWAITING_CDATA,
        READING_CONTENT
    };

    State state = State::SEARCH_HEADER;
    std::string currentPath;
    std::vector<std::string> contentLines;

    auto finishBlock = [&]() {
        if (!currentPath.empty() && !contentLines.empty()) {
            if (!isPlaceholderOrInvalidPath(currentPath)) {
                std::string fullContent;
                for (size_t idx = 0; idx < contentLines.size(); ++idx) {
                    fullContent += contentLines[idx];
                    fullContent += '\n';
                }

                auto it = std::find_if(results.begin(), results.end(), [&](const ExtractedFile& f) {
                    return f.path == currentPath;
                });
                if (it != results.end()) {
                    it->content = std::move(fullContent);
                } else {
                    results.push_back({currentPath, std::move(fullContent)});
                }
            }
        }
        currentPath.clear();
        contentLines.clear();
        state = State::SEARCH_HEADER;
    };

    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string& rawLine = lines[i];
        std::string trimmed = trim(rawLine);

        switch (state) {
            case State::SEARCH_HEADER: {
                if (trimmed.rfind(startPrefix, 0) == 0) {
                    // Zeile beginnt mit <file
                    size_t afterPrefix = startPrefix.size();
                    if (afterPrefix >= trimmed.size() ||
                        std::isspace(static_cast<unsigned char>(trimmed[afterPrefix])) ||
                        trimmed[afterPrefix] == '>') {

                        currentPath = extractAttribute(trimmed, "path");
                        if (currentPath == "makefile") {
                            currentPath = "Makefile";
                        }

                        // Enthält die Zeile auch bereits das CDATA-Start-Tag?
                        if (trimmed.find(cdStart) != std::string::npos) {
                            state = State::READING_CONTENT;
                        } else {
                            state = State::AWAITING_CDATA;
                        }
                    }
                }
                break;
            }

            case State::AWAITING_CDATA: {
                if (trimmed.empty()) {
                    // Leere Zeilen vor dem CDATA-Start ignorieren
                    break;
                }
                if (trimmed.rfind(cdStart, 0) == 0) {
                    state = State::READING_CONTENT;
                } else {
                    // Kein CDATA-Block: Inhalt beginnt direkt mit dieser Zeile
                    state = State::READING_CONTENT;
                    contentLines.push_back(rawLine);
                }
                break;
            }

            case State::READING_CONTENT: {
                // Eindeutige Begrenzer als eigenständige Zeile prüfen
                if (trimmed == combinedEnd || trimmed == endTagStr || trimmed == cdEnd) {
                    // Falls die Begrenzer aufgeteilt sind: CDATA-Ende gefolgt von </file> in nächster Zeile
                    if (trimmed == cdEnd && i + 1 < lines.size() && trim(lines[i + 1]) == endTagStr) {
                        ++i; // Folgezeile mit </file> konsumieren
                    }
                    finishBlock();
                    break;
                }

                // Reguläre Quelltext-Zeile intakt übernehmen
                contentLines.push_back(rawLine);
                break;
            }
        }
    }

    return results;
}

/**
 * @brief Extrahiert strukturierte Aufgaben-Schritte aus einem <plan>-Block der Antwort.
 * @param response Die vollständige Antwort der KI als String.
 * @return Liste der extrahierten Einzelschritte als TaskStep-Objekte.
 */
std::vector<TaskStep> FileExtractor::extractPlan(const std::string& response) {
    std::vector<TaskStep> steps;
    const std::vector<std::string> lines = splitIntoLines(response);

    bool insidePlan = false;
    bool insideStep = false;

    TaskStep currentStep;
    std::string currentDesc;

    for (const auto& rawLine : lines) {
        std::string trimmed = trim(rawLine);

        if (!insidePlan) {
            if (trimmed.find("<plan>") != std::string::npos) {
                insidePlan = true;
            }
            continue;
        }

        if (trimmed.find("</plan>") != std::string::npos) {
            if (insideStep) {
                currentStep.description = trim(currentDesc);
                steps.push_back(std::move(currentStep));
                insideStep = false;
            }
            break;
        }

        if (!insideStep) {
            if (trimmed.rfind("<step", 0) == 0) {
                insideStep = true;
                currentDesc.clear();

                std::string idStr = extractAttribute(trimmed, "id");
                currentStep.title = extractAttribute(trimmed, "title");
                try {
                    currentStep.id = idStr.empty() ? static_cast<int>(steps.size() + 1) : std::stoi(idStr);
                } catch (...) {
                    currentStep.id = static_cast<int>(steps.size() + 1);
                }

                // Prüfen ob step auf derselben Zeile schließt
                size_t closePos = trimmed.find("</step>");
                if (closePos != std::string::npos) {
                    size_t tagEnd = trimmed.find('>');
                    if (tagEnd != std::string::npos && tagEnd < closePos) {
                        currentStep.description = trim(trimmed.substr(tagEnd + 1, closePos - tagEnd - 1));
                    }
                    steps.push_back(std::move(currentStep));
                    insideStep = false;
                }
            }
        } else {
            if (trimmed.find("</step>") != std::string::npos) {
                size_t closePos = trimmed.find("</step>");
                if (closePos > 0) {
                    std::string linePart = trimmed.substr(0, closePos);
                    if (!trim(linePart).empty()) {
                        currentDesc += (currentDesc.empty() ? "" : "\n") + linePart;
                    }
                }
                currentStep.description = trim(currentDesc);
                steps.push_back(std::move(currentStep));
                insideStep = false;
            } else {
                currentDesc += (currentDesc.empty() ? "" : "\n") + rawLine;
            }
        }
    }

    return steps;
}

/**
 * @brief Extrahiert Metadaten (Confidence, Externe Blocker, Reasoning) aus einem <meta>-Block.
 * @param response Die vollständige Antwort der KI als String.
 * @return Extrahierte Metadaten-Struktur.
 */
ExecutionMetadata FileExtractor::extractMetadata(const std::string& response) {
    ExecutionMetadata meta;
    const std::vector<std::string> lines = splitIntoLines(response);

    bool insideMeta = false;
    bool insideReasoning = false;
    std::string reasoningText;

    for (const auto& rawLine : lines) {
        std::string trimmed = trim(rawLine);

        if (!insideMeta) {
            if (trimmed.find("<meta>") != std::string::npos) {
                insideMeta = true;
            }
            continue;
        }

        if (trimmed.find("</meta>") != std::string::npos) {
            break;
        }

        // Confidence
        if (trimmed.find("<confidence>") != std::string::npos) {
            std::string conf = extractTagContent(trimmed, "<confidence>", "</confidence>");
            std::transform(conf.begin(), conf.end(), conf.begin(), ::toupper);
            if (conf == "HIGH" || conf == "MEDIUM" || conf == "LOW") {
                meta.confidence = conf;
            }
            continue;
        }

        // External Blocker
        if (trimmed.find("<external_blocker>") != std::string::npos) {
            std::string blocker = extractTagContent(trimmed, "<external_blocker>", "</external_blocker>");
            std::transform(blocker.begin(), blocker.end(), blocker.begin(), ::toupper);
            meta.externalBlocker = (blocker == "YES" || blocker == "TRUE" || blocker == "1");
            continue;
        }

        // Reasoning Start/Ende
        if (trimmed.find("<reasoning>") != std::string::npos) {
            if (trimmed.find("</reasoning>") != std::string::npos) {
                meta.reasoning = extractTagContent(trimmed, "<reasoning>", "</reasoning>");
            } else {
                insideReasoning = true;
                size_t startPos = trimmed.find("<reasoning>") + 11;
                std::string initial = trim(trimmed.substr(startPos));
                if (!initial.empty()) {
                    reasoningText = initial;
                }
            }
            continue;
        }

        if (insideReasoning) {
            if (trimmed.find("</reasoning>") != std::string::npos) {
                size_t endPos = trimmed.find("</reasoning>");
                std::string ending = trim(trimmed.substr(0, endPos));
                if (!ending.empty()) {
                    reasoningText += (reasoningText.empty() ? "" : "\n") + ending;
                }
                meta.reasoning = trim(reasoningText);
                insideReasoning = false;
            } else {
                reasoningText += (reasoningText.empty() ? "" : "\n") + rawLine;
            }
        }
    }

    if (!reasoningText.empty() && meta.reasoning.empty()) {
        meta.reasoning = trim(reasoningText);
    }

    return meta;
}
