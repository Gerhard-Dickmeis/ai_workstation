/**
 * @file GitController.hpp
 * @brief Deklaration der Klasse GitController zur Ausführung von Git-Operationen.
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

#pragma once

#include "core/GitModels.h"
#include "core/GitParser.hpp"
#include <string>
#include <vector>
#include <mutex>

namespace core {

/**
 * @class GitController
 * @brief Kapselt die Interaktion mit dem Git-Versionskontrollsystem für ein Projekt.
 */
class GitController {
public:
    /**
     * @brief Konstruktor für den GitController.
     * @param repoPath Absoluter oder relativer Pfad zum Git-Repository (Standard: aktuelles Verzeichnis).
     */
    explicit GitController(const std::string& repoPath = "");

    /**
     * @brief Standard-Destruktor.
     */
    virtual ~GitController() = default;

    /**
     * @brief Setzt das Basisverzeichnis des Git-Repositories neu.
     * @param repoPath Neuer Pfad zum Arbeitsbereich.
     */
    void setRepoPath(const std::string& repoPath);

    /**
     * @brief Liefert das aktuelle Repository-Basisverzeichnis zurück.
     * @return Absoluter oder relativer Pfad als std::string.
     */
    const std::string& getRepoPath() const;

    /**
     * @brief Prüft, ob das konfigurierte Verzeichnis ein initialisiertes Git-Repository ist.
     * @return true, falls 'git rev-parse --is-inside-work-tree' erfolgreich ist.
     */
    bool isGitRepo() const;

    /**
     * @brief Initialisiert ein neues Git-Repository im aktuellen Verzeichnis ('git init').
     * @return true bei Erfolg.
     */
    bool initRepo();

    /**
     * @brief Stellt sicher, dass eine .gitignore existiert und versteckte Verzeichnisse (z. B. .orchestrator/) ignoriert.
     */
    void ensureGitIgnore() const;

    /**
     * @brief Ermittelt den vollständigen Status des Repositories (Branch, Ahead/Behind, Dateien).
     * @return GitStatus Struktur.
     */
    GitStatus getStatus() const;

    /**
     * @brief Ermittelt alle lokalen und Remote-Branches.
     * @return Vektor von GitBranch-Objekten.
     */
    std::vector<GitBranch> getBranches() const;

    /**
     * @brief Ruft die Commit-Historie ab.
     * @param maxCount Maximale Anzahl zurückzugebender Commits (Standard: 25).
     * @return Vektor von GitCommit-Objekten.
     */
    std::vector<GitCommit> getLog(int maxCount = 25) const;

    /**
     * @brief Liefert das strukturierte Diff für eine einzelne Datei.
     * @param filePath Relativer Dateipfad im Projekt.
     * @param staged True für Staging-Diff (Index gegen HEAD), false für Worktree-Diff.
     * @return GitFileDiff Struktur.
     */
    GitFileDiff getDiff(const std::string& filePath, bool staged = false) const;

    /**
     * @brief Liefert das strukturierte Diff aller modifizierten Dateien.
     * @param staged True für Staged-Diff, false für Unstaged-Diff.
     * @return Vektor von GitFileDiff-Strukturen.
     */
    std::vector<GitFileDiff> getAllDiffs(bool staged = false) const;

    /**
     * @brief Ruft das rohe Unified Diff als Zeichenkette ab.
     * @param filePath Relativer Pfad der Datei.
     * @param staged True für Staging-Diff, false für Arbeitsverzeichnis.
     * @return Roher Diff-Text.
     */
    std::string getRawDiff(const std::string& filePath, bool staged = false) const;

    /**
     * @brief Nimmt eine Datei in den Staging-Bereich (Index) auf ('git add').
     * @param filePath Relativer Pfad der Datei.
     * @return true bei Erfolg.
     */
    bool stageFile(const std::string& filePath);

    /**
     * @brief Entfernt eine Datei aus dem Staging-Bereich ('git restore --staged').
     * @param filePath Relativer Pfad der Datei.
     * @return true bei Erfolg.
     */
    bool unstageFile(const std::string& filePath);

    /**
     * @brief Staged alle Änderungen im gesamten Projekt ('git add -A').
     * @return true bei Erfolg.
     */
    bool stageAll();

    /**
     * @brief Setzt alle gestagten Änderungen zurück ('git restore --staged .').
     * @return true bei Erfolg.
     */
    bool unstageAll();

    /**
     * @brief Erstellt einen Commit mit den aktuell im Index gestagten Änderungen.
     * @param message Die Commit-Nachricht.
     * @return true bei Erfolg.
     */
    bool commit(const std::string& message);

    /**
     * @brief Erstellt einen neuen Branch und wechselt optional darauf.
     * @param branchName Name des zu erstellenden Branches.
     * @param checkout True, um direkt auf den neuen Branch zu wechseln.
     * @return true bei Erfolg.
     */
    bool createBranch(const std::string& branchName, bool checkout = true);

    /**
     * @brief Wechselt auf einen bestehenden Branch ('git checkout').
     * @param branchName Name des Ziel-Branches.
     * @return true bei Erfolg.
     */
    bool checkoutBranch(const std::string& branchName);

    /**
     * @brief Führt einen Git-Merge von einem Quell-Branch in einen Ziel-Branch aus.
     * @param sourceBranch Name des Quell-Branches (dessen Änderungen übernommen werden).
     * @param targetBranch Name des Ziel-Branches (in den zusammengeführt wird).
     * @param output Optionaler Zeiger zur Aufnahme der Befehlsausgabe.
     * @return true bei Erfolg, false bei Konflikten oder Fehlern.
     */
    bool mergeBranches(const std::string& sourceBranch, const std::string& targetBranch, std::string* output = nullptr);

    /**
     * @brief Verwirft lokale Änderungen einer Datei unwiderruflich ('git restore').
     * @param filePath Relativer Pfad der Datei.
     * @return true bei Erfolg.
     */
    bool discardChanges(const std::string& filePath);

    /**
     * @brief Sendet Commits an das Remote-Repository ('git push').
     * @param output Optionaler Zeiger zur Aufnahme der Befehlsausgabe.
     * @return true bei Erfolg.
     */
    bool push(std::string* output = nullptr);

    /**
     * @brief Zieht Commits vom Remote-Repository ('git pull').
     * @param output Optionaler Zeiger zur Aufnahme der Befehlsausgabe.
     * @return true bei Erfolg.
     */
    bool pull(std::string* output = nullptr);

    /**
     * @brief Aktualisiert Remote-Tracking-Branches ohne Merge ('git fetch').
     * @param output Optionaler Zeiger zur Aufnahme der Befehlsausgabe.
     * @return true bei Erfolg.
     */
    bool fetch(std::string* output = nullptr);

private:
    /**
     * @brief Führt einen Git-Befehl im konfigurierten Verzeichnis aus und fängt Ausgaben ab.
     * @param gitArgs Argumente nach 'git' (z. B. "status --porcelain").
     * @param output Optionaler Ausgabepuffer für stdout/stderr.
     * @param exitCode Optionaler Rückgabewert des Prozesses.
     * @return true, falls der Prozess mit Exit-Code 0 beendet wurde.
     */
    bool executeCommand(const std::string& gitArgs, std::string* output = nullptr, int* exitCode = nullptr) const;

    /**
     * @brief Maskiert ein Argument für die sichere Ausführung in der POSIX-Shell.
     * @param arg Zu maskierender String.
     * @return Maskierter String in einfachen Anführungszeichen.
     */
    static std::string escapeShellArg(const std::string& arg);

    std::string m_repoPath;
    mutable std::recursive_mutex m_mutex;
};

} // namespace core
