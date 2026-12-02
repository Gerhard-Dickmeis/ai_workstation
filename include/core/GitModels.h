/**
 * @file GitModels.h
 * @brief Deklaration der Datenstrukturen und Modelle für die Git-Integration.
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

#include <string>
#include <vector>

namespace core {

/**
 * @enum GitFileStatus
 * @brief Status einer Datei im Git-Arbeitsverzeichnis bzw. Index.
 */
enum class GitFileStatus {
    Unmodified,  ///< Unverändert im Arbeitsbaum und Index
    Modified,    ///< Datei modifiziert (M)
    Added,       ///< Neu hinzugefügt / gestaged (A)
    Deleted,     ///< Datei gelöscht (D)
    Renamed,     ///< Datei umbenannt oder verschoben (R)
    Copied,      ///< Datei kopiert (C)
    Untracked,   ///< Nicht von Git verfolgte Datei (??)
    Ignored,     ///< Durch .gitignore ignorierte Datei (!!)
    Conflict,    ///< Merge-Konflikt (U)
    Unknown      ///< Unbekannter Zustand
};

/**
 * @struct GitFileEntry
 * @brief Repräsentiert eine Datei im Git-Repository mit Staging- und Arbeitskopie-Status.
 */
struct GitFileEntry {
    std::string path;                                          ///< Relativer Dateipfad im Repository
    std::string old_path;                                      ///< Vorheriger Dateipfad (bei Rename / Move)
    GitFileStatus status = GitFileStatus::Unknown;             ///< Primärstatus zur Anzeige
    GitFileStatus index_status = GitFileStatus::Unmodified;    ///< Status im Staging Index (Porcelain X)
    GitFileStatus worktree_status = GitFileStatus::Unmodified; ///< Status im Worktree (Porcelain Y)
    bool staged = false;                                       ///< Enthält für den nächsten Commit vorgemerkte Änderungen
    bool unstaged = false;                                     ///< Enthält ungestagte Änderungen im Arbeitsverzeichnis
    int additions = 0;                                         ///< Zeilenhinzufügungen laut Diff
    int deletions = 0;                                         ///< Zeilenlöschungen laut Diff
};

/**
 * @struct GitBranch
 * @brief Metadaten eines lokalen oder entfernten Git-Branches.
 */
struct GitBranch {
    std::string name;             ///< Branch-Name (z. B. "main" oder "feature/ui")
    bool is_current = false;      ///< True, falls dieser Branch aktuell ausgecheckt ist
    bool is_remote = false;       ///< True für Remote-Tracking-Branches (origin/...)
    std::string upstream;         ///< Zugeordneter Upstream-Branch (z. B. "origin/main")
    int ahead = 0;                ///< Anzahl lokaler Commits vor dem Upstream
    int behind = 0;               ///< Anzahl Commits hinter dem Upstream
};

/**
 * @struct GitCommit
 * @brief Repräsentiert einen Commit im Git-Verlauf.
 */
struct GitCommit {
    std::string hash;             ///< Vollständiger 40-Zeichen SHA-1 Commit-Hash
    std::string short_hash;       ///< Gekürzter Commit-Hash (7-8 Zeichen)
    std::string author;           ///< Name des Autors
    std::string email;            ///< E-Mail-Adresse des Autors
    std::string date;             ///< Erstellungsdatum / Zeitstempel
    std::string message;          ///< Commit-Nachricht
};

/**
 * @struct GitStatus
 * @brief Aggregierter Gesamtzustand des Git-Repositories.
 */
struct GitStatus {
    bool is_repo = false;                 ///< Gibt an, ob das aktuelle Verzeichnis ein gültiges Git-Repo ist
    std::string current_branch;           ///< Name des aktiven Branches
    std::string upstream_branch;          ///< Name des Upstreams (falls vorhanden)
    int ahead = 0;                        ///< Lokale Commits vor dem Remote-Branch
    int behind = 0;                       ///< Lokale Commits hinter dem Remote-Branch
    std::vector<GitFileEntry> files;      ///< Liste aller geänderten / ungetrackten Dateien

    /**
     * @brief Prüft, ob das Arbeitsverzeichnis und der Index sauber sind.
     * @return true, falls keine Modifikationen vorliegen.
     */
    bool is_clean() const {
        return files.empty();
    }
};

/**
 * @struct GitDiffLine
 * @brief Eine Zeile innerhalb eines Diff-Hunks.
 */
struct GitDiffLine {
    enum class Type {
        Context,   ///< Unveränderte Kontextzeile (' ')
        Addition,  ///< Hinzugefügte Zeile ('+')
        Deletion,  ///< Gelöschte Zeile ('-')
        Header     ///< Hunk- oder Datei-Header
    };
    Type type = Type::Context;
    int old_line_num = -1;  ///< Zeilennummer in der Originaldatei (-1 wenn nicht zutreffend)
    int new_line_num = -1;  ///< Zeilennummer in der neuen Datei (-1 wenn nicht zutreffend)
    std::string text;       ///< Reiner Zeilentext ohne Präfix
};

/**
 * @struct GitDiffHunk
 * @brief Repräsentiert einen zusammenhängenden Änderungsblock (Hunk) im Unified Diff.
 */
struct GitDiffHunk {
    std::string header;               ///< Hunk-Kopfzeile (z. B. "@@ -10,5 +10,8 @@")
    int old_start = 0;                ///< Startzeile im Originaldokument
    int old_lines = 0;                ///< Zeilenanzahl im Original
    int new_start = 0;                ///< Startzeile im geänderten Dokument
    int new_lines = 0;                ///< Zeilenanzahl im geänderten Dokument
    std::vector<GitDiffLine> lines;   ///< Zeilen des Hunks
};

/**
 * @struct GitFileDiff
 * @brief Diff-Informationen zu einer Datei.
 */
struct GitFileDiff {
    std::string file_path;             ///< Zieldateipfad
    std::string old_file_path;         ///< Ursprünglicher Dateipfad bei Rename/Move
    std::vector<GitDiffHunk> hunks;    ///< Liste aller Hunks
    bool is_binary = false;            ///< True, falls es sich um Binärdaten handelt
    int additions = 0;                 ///< Summe aller hinzugefügten Zeilen
    int deletions = 0;                 ///< Summe aller entfernten Zeilen
};

} // namespace core
