/**
 * @file GitParser.hpp
 * @brief Deklaration der Klasse GitParser zum Parsen von Git CLI-Ausgaben.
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
#include <string>
#include <vector>

namespace core {

/**
 * @class GitParser
 * @brief Statische Hilfsklasse zum Parsen von Git-Kommandozeilenausgaben in typisierte Datenstrukturen.
 */
class GitParser {
public:
    GitParser() = delete;

    /**
     * @brief Parst die Ausgabe von 'git status --porcelain=v1 -b -uall'.
     * @param output Standardausgabe des Git-Status-Befehls.
     * @return GitStatus Struktur mit Branch-Informationen und Dateiliste.
     */
    static GitStatus parseStatus(const std::string& output);

    /**
     * @brief Parst die Ausgabe von 'git branch -a -vv'.
     * @param output Standardausgabe des Git-Branch-Befehls.
     * @return Vektor mit GitBranch-Einträgen.
     */
    static std::vector<GitBranch> parseBranches(const std::string& output);

    /**
     * @brief Parst die Ausgabe von 'git log' mit Unit- und Record-Delimitern.
     * @param output Standardausgabe des Git-Log-Befehls.
     * @return Vektor mit GitCommit-Einträgen.
     */
    static std::vector<GitCommit> parseLog(const std::string& output);

    /**
     * @brief Parst ein Unified Diff über mehrere Dateien.
     * @param diff_output Vollständige Ausgabe von 'git diff'.
     * @return Vektor mit GitFileDiff-Strukturen für jede betroffene Datei.
     */
    static std::vector<GitFileDiff> parseDiff(const std::string& diff_output);

    /**
     * @brief Parst das Diff für eine einzelne Datei.
     * @param diff_output Ausgabe von 'git diff -- <file>'.
     * @return GitFileDiff Struktur.
     */
    static GitFileDiff parseSingleFileDiff(const std::string& diff_output);

    /**
     * @brief Wandelt ein Git Porcelain-Statuszeichen in das entsprechende Enum um.
     * @param code Zeichen aus der Porcelain-Ausgabe ('M', 'A', 'D', 'R', 'C', '?', '!', 'U', ' ').
     * @return GitFileStatus Enum-Wert.
     */
    static GitFileStatus parseStatusCode(char code);

    /**
     * @brief Liefert die menschenlesbare Bezeichnung eines GitFileStatus zurück.
     * @param status Enum-Wert.
     * @return Lokalisierte deutsche Bezeichnung.
     */
    static std::string statusToString(GitFileStatus status);

    /**
     * @brief Liefert den kurzen Ein-Buchstaben-Code für die Anzeige.
     * @param status Enum-Wert.
     * @return Kürzel ("M", "A", "D", "R", "C", "?", "!", "U", " ").
     */
    static std::string statusToShortCode(GitFileStatus status);

private:
    static std::string trim(const std::string& str);
    static std::string unquotePath(const std::string& path);
};

} // namespace core
