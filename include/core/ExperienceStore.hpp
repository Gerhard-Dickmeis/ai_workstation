/**
 * @file ExperienceStore.hpp
 * @brief Deklaration des Erfahrungsgedächtnisses und der Reifegrad-Steuerung für Data.
 * @author Gerhard Dickmeis
 */
#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <unordered_map>

/**
 * @struct DomainExperience
 * @brief Repräsentiert die gesammelten Erfahrungen in einer spezifischen Technologiedomäne.
 */
struct DomainExperience {
    std::string domain;                  ///< Name der Domäne (z. B. "Audio/ALSA", "GTK4/UI")
    int successCount = 0;                ///< Anzahl erfolgreicher Builds/Tasks
    int failureCount = 0;                ///< Anzahl fehlgeschlagener Versuche / RedFlags
    int maturityLevel = 1;               ///< Reifegrad: 1 (Einsteiger), 2 (Fortgeschritten), 3 (Erfahren)
    std::vector<std::string> guardrails; ///< Gelernte Leitplanken / Regeln
};

/**
 * @class ExperienceStore
 * @brief Verwaltet persistente Erfahrungswerte und Leitplanken (global und projektspezifisch).
 */
class ExperienceStore {
public:
    ExperienceStore();
    explicit ExperienceStore(const std::string& projectDir);

    /**
     * @brief Lädt Erfahrungswerte aus globalem und projektbezogenem JSON.
     */
    void load();

    /**
     * @brief Speichert den aktuellen Wissensstand in JSON-Dateien.
     */
    void save();

    /**
     * @brief Ermittelt anhand von Text (Task/Code) die primäre Domäne.
     */
    std::string detectDomain(const std::string& text) const;

    /**
     * @brief Liefert die Erfahrungswerte einer Domäne.
     */
    DomainExperience getDomainExperience(const std::string& domain) const;

    /**
     * @brief Liefert alle gelernten Leitplanken für eine Domäne als formatierte Prompt-Zeilen.
     */
    std::string getGuardrailsPrompt(const std::string& domain) const;

    /**
     * @brief Ermittelt das dynamische Korrektur-Budget (Retries) basierend auf dem Reifegrad.
     */
    int getMaxRetriesForDomain(const std::string& domain) const;

    /**
     * @brief Registriert einen erfolgreichen Teilschritt und aktualisiert den Reifegrad.
     */
    void recordSuccess(const std::string& domain, const std::string& learnedRule = "");

    /**
     * @brief Registriert einen Fehlschlag / Rote Fahne.
     */
    void recordFailure(const std::string& domain);

    /**
     * @brief Fügt einer Domäne eine Leitplanke/Regel hinzu.
     */
    void addGuardrail(const std::string& domain, const std::string& rule);

    /**
     * @brief Löscht alle gesammelten Erfahrungen einer Domäne oder setzt alles zurück.
     */
    void clearDomain(const std::string& domain);
    void resetAll();

    /**
     * @brief Liefert alle bekannten Domänen.
     */
    std::vector<DomainExperience> getAllExperiences() const;

    void setProjectDir(const std::string& dir) {
        projectDir_ = dir;
        load();
    }

private:
    void recalculateMaturity(DomainExperience& exp);
    std::filesystem::path getGlobalFilePath() const;
    std::filesystem::path getProjectFilePath() const;

    std::string projectDir_;
    std::unordered_map<std::string, DomainExperience> experiences_;
};