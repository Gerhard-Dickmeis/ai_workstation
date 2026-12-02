/**
 * @file ExperienceStore.cpp
 * @brief Implementierung des Erfahrungsgedächtnisses und der Reifegrad-Steuerung.
 * @author Gerhard Dickmeis
 */
#include "core/ExperienceStore.hpp"
#include "ConfigManager.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <algorithm>

using json = nlohmann::json;

namespace {
std::string toLower(std::string str) {
    std::transform(str.begin(), str.end(), str.begin(), ::tolower);
    return str;
}
} // anonymer Namespace

ExperienceStore::ExperienceStore()
    : ExperienceStore("") {
}

ExperienceStore::ExperienceStore(const std::string& projectDir)
    : projectDir_(projectDir) {
    load();
}

std::filesystem::path ExperienceStore::getGlobalFilePath() const {
    return ConfigManager::getConfigDir() / "experience.json";
}

std::filesystem::path ExperienceStore::getProjectFilePath() const {
    if (projectDir_.empty()) return {};
    return std::filesystem::path(projectDir_) / ".orchestrator" / "experience.json";
}

void ExperienceStore::recalculateMaturity(DomainExperience& exp) {
    int total = exp.successCount + exp.failureCount;
    if (total < 3) {
        exp.maturityLevel = 1; // Einsteiger
    } else {
        double ratio = static_cast<double>(exp.successCount) / static_cast<double>(total);
        if (ratio >= 0.8 && exp.successCount >= 6) {
            exp.maturityLevel = 3; // Erfahren (Hans)
        } else if (ratio >= 0.5) {
            exp.maturityLevel = 2; // Fortgeschritten
        } else {
            exp.maturityLevel = 1;
        }
    }
}

void ExperienceStore::load() {
    experiences_.clear();

    // Standard-Domänen vorinitialisieren
    experiences_["General/C++"] = {"General/C++", 0, 0, 1, {}};
    experiences_["Audio/ALSA"] = {"Audio/ALSA", 0, 0, 1, {"Vor Zugriff auf Audio-Hardware immer 'aplay -l' oder Device-Prüfung vorsehen."}};
    experiences_["GTK4/UI"] = {"GTK4/UI", 0, 0, 1, {"GTK4 verwendet set_child() statt add(), Widgets dürfen nicht mehrfach eingehängt werden."}};
    experiences_["Build/Linker"] = {"Build/Linker", 0, 0, 1, {"Header und Source synchron halten; pkg-config Flags im Makefile vollständig einbinden."}};
    experiences_["Core/Concurrency"] = {"Core/Concurrency", 0, 0, 1, {"Hintergrund-Threads dürfen UI-Elemente ausschließlich via Glib::signal_idle() berühren."}};

    auto loadFromFile = [this](const std::filesystem::path& path) {
        if (!std::filesystem::exists(path)) return;
        try {
            std::ifstream ifs(path);
            if (!ifs.is_open()) return;
            json j;
            ifs >> j;
            if (j.is_array()) {
                for (const auto& item : j) {
                    std::string d = item.value("domain", "");
                    if (d.empty()) continue;
                    auto& exp = experiences_[d];
                    exp.domain = d;
                    exp.successCount = std::max(exp.successCount, item.value("success_count", 0));
                    exp.failureCount = std::max(exp.failureCount, item.value("failure_count", 0));
                    exp.maturityLevel = item.value("maturity_level", 1);
                    if (item.contains("guardrails") && item["guardrails"].is_array()) {
                        for (const auto& rule : item["guardrails"]) {
                            std::string r = rule.get<std::string>();
                            if (std::find(exp.guardrails.begin(), exp.guardrails.end(), r) == exp.guardrails.end()) {
                                exp.guardrails.push_back(r);
                            }
                        }
                    }
                    recalculateMaturity(exp);
                }
            }
        } catch (...) {}
    };

    loadFromFile(getGlobalFilePath());
    loadFromFile(getProjectFilePath());
}

void ExperienceStore::save() {
    json j = json::array();
    for (const auto& [_, exp] : experiences_) {
        json item;
        item["domain"] = exp.domain;
        item["success_count"] = exp.successCount;
        item["failure_count"] = exp.failureCount;
        item["maturity_level"] = exp.maturityLevel;
        item["guardrails"] = exp.guardrails;
        j.push_back(item);
    }

    auto saveToFile = [&j](const std::filesystem::path& path) {
        if (path.empty()) return;
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream ofs(path);
        if (ofs.is_open()) {
            ofs << j.dump(4);
        }
    };

    saveToFile(getGlobalFilePath());
    saveToFile(getProjectFilePath());
}

std::string ExperienceStore::detectDomain(const std::string& text) const {
    std::string lower = toLower(text);
    if (lower.find("audio") != std::string::npos || lower.find("alsa") != std::string::npos ||
        lower.find("aplay") != std::string::npos || lower.find("piper") != std::string::npos ||
        lower.find("whisper") != std::string::npos || lower.find("sound") != std::string::npos) {
        return "Audio/ALSA";
    }
    if (lower.find("gtk") != std::string::npos || lower.find("widget") != std::string::npos ||
        lower.find("window") != std::string::npos || lower.find("dialog") != std::string::npos ||
        lower.find("button") != std::string::npos || lower.find("gui") != std::string::npos) {
        return "GTK4/UI";
    }
    if (lower.find("thread") != std::string::npos || lower.find("mutex") != std::string::npos ||
        lower.find("atomic") != std::string::npos || lower.find("async") != std::string::npos) {
        return "Core/Concurrency";
    }
    if (lower.find("linker") != std::string::npos || lower.find("undefined reference") != std::string::npos ||
        lower.find("makefile") != std::string::npos || lower.find("build") != std::string::npos) {
        return "Build/Linker";
    }
    return "General/C++";
}

DomainExperience ExperienceStore::getDomainExperience(const std::string& domain) const {
    auto it = experiences_.find(domain);
    if (it != experiences_.end()) {
        return it->second;
    }
    return {domain, 0, 0, 1, {}};
}

std::string ExperienceStore::getGuardrailsPrompt(const std::string& domain) const {
    auto exp = getDomainExperience(domain);
    if (exp.guardrails.empty()) {
        return "";
    }

    std::string prompt = "\n=== GELERNTE LEITPLANKEN & ERFAHRUNGSREGELN (Domäne: " + domain + ", Reifegrad: " +
                         std::to_string(exp.maturityLevel) + ") ===\n";
    for (size_t i = 0; i < exp.guardrails.size(); ++i) {
        prompt += std::to_string(i + 1) + ". " + exp.guardrails[i] + "\n";
    }
    prompt += "Beachte diese Regeln strikt, um bereits in der Vergangenheit aufgetretene Fehler zu verhindern.\n";
    return prompt;
}

int ExperienceStore::getMaxRetriesForDomain(const std::string& domain) const {
    auto exp = getDomainExperience(domain);
    switch (exp.maturityLevel) {
        case 3: return 5; // Erfahrener Modus: Höchste Toleranz, große Schritte
        case 2: return 3; // Fortgeschritten
        case 1:
        default: return 2; // Einsteiger: Frühes Stoppen bei Unsicherheit
    }
}

void ExperienceStore::recordSuccess(const std::string& domain, const std::string& learnedRule) {
    auto& exp = experiences_[domain];
    exp.domain = domain;
    exp.successCount++;
    if (!learnedRule.empty()) {
        if (std::find(exp.guardrails.begin(), exp.guardrails.end(), learnedRule) == exp.guardrails.end()) {
            exp.guardrails.push_back(learnedRule);
        }
    }
    recalculateMaturity(exp);
    save();
}

void ExperienceStore::recordFailure(const std::string& domain) {
    auto& exp = experiences_[domain];
    exp.domain = domain;
    exp.failureCount++;
    recalculateMaturity(exp);
    save();
}

void ExperienceStore::addGuardrail(const std::string& domain, const std::string& rule) {
    if (rule.empty()) return;
    auto& exp = experiences_[domain];
    exp.domain = domain;
    if (std::find(exp.guardrails.begin(), exp.guardrails.end(), rule) == exp.guardrails.end()) {
        exp.guardrails.push_back(rule);
    }
    save();
}

void ExperienceStore::clearDomain(const std::string& domain) {
    experiences_.erase(domain);
    save();
}

void ExperienceStore::resetAll() {
    experiences_.clear();
    save();
    load();
}

std::vector<DomainExperience> ExperienceStore::getAllExperiences() const {
    std::vector<DomainExperience> list;
    for (const auto& [_, exp] : experiences_) {
        list.push_back(exp);
    }
    std::sort(list.begin(), list.end(), [](const DomainExperience& a, const DomainExperience& b) {
        return a.domain < b.domain;
    });
    return list;
}