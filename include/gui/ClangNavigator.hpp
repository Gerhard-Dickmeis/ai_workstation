/**
 * @file ClangNavigator.hpp
 * @brief Deklaration der Klasse ClangNavigator und Datenstrukturen zur Code-Navigation und Referenzsuche via libclang.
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

#pragma once

#include <string>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>
#include <shared_mutex>
#include <mutex>
#include <atomic>
#include <thread>
#include <queue>
#include <condition_variable>
#include <functional>
#include <sigc++/sigc++.h>
#include <clang-c/Index.h>

/**
 * @enum ReferenceKind
 * @brief Art des Symbol-Vorkommens oder Zugriffs im Quellcode.
 */
enum class ReferenceKind {
    Declaration,  ///< Deklaration des Symbols
    Definition,   ///< Definition / Implementierung
    Call,         ///< Funktions- oder Methodenaufruf
    TypeRef,      ///< Verwendung als Typ (Klasse, Struct, Typalias)
    Read,         ///< Lesender Variablen-/Memberzugriff
    Write,        ///< Schreibender Zugriff (Zuweisung, Inkrement/Dekrement)
    Other         ///< Sonstiges Vorkommen
};

/**
 * @struct ReferenceItem
 * @brief Beschreibt ein konkretes Vorkommen / eine Referenz auf ein Symbol im Quelltext.
 */
struct ReferenceItem {
    std::string file_path;                     ///< Absoluter Dateipfad des Vorkommens
    int line = 0;                              ///< Zeilennummer (1-basiert)
    int column = 0;                            ///< Spaltennummer (1-basiert)
    std::string line_preview;                  ///< Quellcode-Zeilenausschnitt zur Kontextanzeige
    ReferenceKind kind = ReferenceKind::Other; ///< Art der Referenz
    std::string symbol_name;                   ///< Name des referenzierten Symbols
};

/**
 * @struct ReferenceSearchResult
 * @brief Bündelt das Abfrageergebnis aller Referenzen eines gesuchten Symbols.
 */
struct ReferenceSearchResult {
    std::string symbol_name;                 ///< Name des gesuchten Symbols
    std::string usr;                         ///< Clang USR (Unified Symbol Resolution) String
    std::vector<ReferenceItem> references;   ///< Gefundene Vorkommen
};

/**
 * @class SymbolReferenceStore
 * @brief Thread-sicherer invertierter Index zur O(1)-Referenzsuche via Clang USR und multithreaded Symbolsuche.
 */
class SymbolReferenceStore {
public:
    SymbolReferenceStore() = default;
    ~SymbolReferenceStore() = default;

    SymbolReferenceStore(const SymbolReferenceStore&) = delete;
    SymbolReferenceStore& operator=(const SymbolReferenceStore&) = delete;

    /**
     * @brief Fügt eine einzelne Referenz für eine USR hinzu.
     * @param usr Eindeutige Clang-Symbol-ID (USR).
     * @param item Das gefundene Vorkommen.
     */
    void add_reference(const std::string& usr, const ReferenceItem& item);

    /**
     * @brief Fügt mehrere Referenzen atomar für eine Datei hinzu.
     * @param file_path Quelltextdatei der Referenzen.
     * @param items Liste von USR- und Referenz-Paaren.
     */
    void add_references_for_file(const std::string& file_path, const std::vector<std::pair<std::string, ReferenceItem>>& items);

    /**
     * @brief Entfernt alle Referenzeinträge einer bestimmten Datei (für inkrementelles Re-Indexing).
     * @param file_path Pfad der zu bereinigenden Datei.
     */
    void clear_file(const std::string& file_path);

    /**
     * @brief Sucht alle Referenzen für eine gegebene USR im speicherresidenten Index (< 1 ms Lookup).
     * @param usr Eindeutige Clang-Symbol-ID.
     * @return Vektor gefundener Referenzen.
     */
    std::vector<ReferenceItem> get_references(const std::string& usr) const;

    /**
     * @brief Sucht alle Referenzen für einen Symbolnamen multithreaded im Index (50% der Cores).
     * @param symbol_name Name des Symbols.
     * @return Vektor gefundener Referenzen.
     */
    std::vector<ReferenceItem> find_references_by_name(const std::string& symbol_name) const;

    /**
     * @brief Prüft, ob ein Symbol (USR) im Index registriert ist.
     * @param usr Eindeutige Clang-Symbol-ID.
     * @return true, falls Referenzen für die USR existieren.
     */
    bool has_usr(const std::string& usr) const;

    /**
     * @brief Liefert die Anzahl einzigartiger Symbole im Index.
     * @return Anzahl bekannter USRs.
     */
    size_t symbol_count() const;

    /**
     * @brief Liefert die Gesamtzahl an erfassten Referenzen über alle Symbole hinweg.
     * @return Summe aller Referenzeinträge.
     */
    size_t reference_count() const;

    /**
     * @brief Löscht alle Einträge aus dem invertierten Index.
     */
    void clear();

    /**
     * @brief Speichert den aktuellen Index in eine JSON-Datei mit Zeitstempeln der Dateien.
     * @param file_path Zieldateipfad.
     * @param file_timestamps Map von Dateipfad zu Zeitstempel.
     * @return true bei Erfolg.
     */
    bool save_to_file(const std::filesystem::path& file_path, const std::unordered_map<std::string, int64_t>& file_timestamps) const;

    /**
     * @brief Lädt den Index aus einer JSON-Datei.
     * @param file_path Quelldateipfad.
     * @param out_file_timestamps Ausgabeparameter für gespeicherte Dateizeitstempel.
     * @return true bei Erfolg.
     */
    bool load_from_file(const std::filesystem::path& file_path, std::unordered_map<std::string, int64_t>& out_file_timestamps);

private:
    mutable std::shared_mutex m_index_mutex;                                        ///< R/W-Mutex für thread-sicheren Zugriff
    std::unordered_map<std::string, std::vector<ReferenceItem>> m_usr_references;   ///< Invertierter Index: USR -> Referenzen
    std::unordered_map<std::string, std::unordered_set<std::string>> m_file_to_usrs;///< Reverse-Mapping: Datei -> USRs
};

/**
 * @struct NavigationResult
 * @brief Enthält das Ergebnis einer Quellcode-Navigationsabfrage (Deklaration / Implementierung).
 */
struct NavigationResult {
    bool success = false;       ///< Gibt an, ob das Ziel erfolgreich lokalisiert werden konnte
    std::string file_path;      ///< Absoluter oder relativer Dateipfad des Zielsymbols
    int line = 0;               ///< Zeilennummer im Ziel (1-basiert)
    int column = 0;             ///< Spaltennummer im Ziel (1-basiert)
};

/**
 * @class ClangNavigator
 * @brief Nutzt libclang zur semantischen Analyse von C++-Quelltexten, zur AST-basierten Symbol-Navigation
 *        sowie für asynchrones, multithreaded Hintergrund-Indexing von Symbol-Referenzen.
 */
class ClangNavigator {
public:
    /**
     * @brief Konstruktor der ClangNavigator-Klasse.
     * @param project_root Wurzelpfad des aktuellen C++-Projekts.
     */
    explicit ClangNavigator(const std::filesystem::path& project_root);

    /**
     * @brief Destruktor der ClangNavigator-Klasse.
     * Beendet Hintergrund-Worker und gibt gecachte Translation Units und den Clang-Index frei.
     */
    ~ClangNavigator();

    /**
     * @brief Aktualisiert das Projekt-Wurzelverzeichnis für nachfolgende Suchen.
     * @param root Neues Basisverzeichnis des Projekts.
     */
    void set_project_root(const std::filesystem::path& root);

    /**
     * @brief Sucht nach der Deklaration des Symbols an der angegebenen Quelltextposition.
     * @param current_file Pfad der Quelltextdatei, in der sich der Cursor befindet.
     * @param line Zeilennummer der Position (1-basiert).
     * @param column Spaltennummer der Position (1-basiert).
     * @param file_content Aktueller Inhalt des Editor-Puffers (ggf. ungespeichert).
     * @return NavigationResult mit Zielpfad und Zeile/Spalte bei Erfolg.
     */
    NavigationResult find_declaration(const std::string& current_file, int line, int column, const std::string& file_content);

    /**
     * @brief Sucht nach der Definition bzw. Implementierung des Symbols an der angegebenen Position.
     * @param current_file Pfad der Quelltextdatei, in der sich der Cursor befindet.
     * @param line Zeilennummer der Position (1-basiert).
     * @param column Spaltennummer der Position (1-basiert).
     * @param file_content Aktueller Inhalt des Editor-Puffers (ggf. ungespeichert).
     * @return NavigationResult mit Zielpfad und Zeile/Spalte bei Erfolg.
     */
    NavigationResult find_implementation(const std::string& current_file, int line, int column, const std::string& file_content);

    /**
     * @brief Sucht alle Referenzen und Verwendungen eines Symbols projektweit (< 10 ms Abfragezeit via USR-Lookup).
     * @param current_file Pfad der Quelltextdatei, in der sich der Cursor befindet.
     * @param line Zeilennummer der Cursor-Position (1-basiert).
     * @param column Spaltennummer der Cursor-Position (1-basiert).
     * @param file_content Aktueller Inhalt des Editor-Puffers (ggf. ungespeichert).
     * @param open_buffers Liste weiterer aktuell geöffneter Dateien und Pufferinhalte für Fallback-Suchen.
     * @return ReferenceSearchResult Struktur mit Symbolname, USR und Liste aller Referenzen.
     */
    ReferenceSearchResult find_all_references(
        const std::string& current_file,
        int line,
        int column,
        const std::string& file_content,
        const std::vector<std::pair<std::string, std::string>>& open_buffers = {}
    );

    /**
     * @brief Liefert den internen Symbol-Referenz-Store.
     * @return Referenz auf den SymbolReferenceStore.
     */
    SymbolReferenceStore& get_reference_store() { return m_ref_store; }

    /**
     * @brief Liefert den internen Symbol-Referenz-Store (const).
     * @return Konstante Referenz auf den SymbolReferenceStore.
     */
    const SymbolReferenceStore& get_reference_store() const { return m_ref_store; }

    /**
     * @brief Bereinigt den gesamten Referenzindex.
     */
    void clear_reference_index();

    /**
     * @brief Startet die asynchrone Vollindizierung aller C++-Dateien im Projekt im Hintergrund (multithreaded mit 50% der Cores).
     */
    void start_indexing_async();

    /**
     * @brief Aktualisiert den Index für eine geänderte/gespeicherte Datei asynchron im Hintergrund (inkrementell).
     * @param file_path Dateipfad der geänderten Datei.
     * @param file_content Aktueller Dateiinhalt im Editor-Puffer (optional, falls leer wird von Platte gelesen).
     */
    void update_file_async(const std::string& file_path, const std::string& file_content = "");

    /**
     * @brief Lädt den gecachten Index aus der .orchestrator-Datei des Projekts.
     * @return true, falls der Cache existierte und erfolgreich geladen wurde.
     */
    bool load_index_cache();

    /**
     * @brief Speichert den aktuellen Index in die .orchestrator-Datei des Projekts.
     * @return true bei Erfolg.
     */
    bool save_index_cache() const;

    /**
     * @brief Ermittelt den Pfad zur Indexdatei (.orchestrator/symbol_index.json).
     * @return Pfad zur Indexdatei.
     */
    std::filesystem::path get_index_file_path() const;

    /**
     * @brief Prüft, ob der Hintergrund-Indexer aktuell arbeitet.
     * @return true, falls Indizierung läuft.
     */
    bool is_indexing() const { return m_indexing_active.load(); }

    /**
     * @brief Signal für Indizierungsfortschritt (aktuell bearbeitete Datei, Prozent 0..100).
     * @return Signal-Objekt.
     */
    sigc::signal<void(const std::string&, int)> signal_indexing_progress() { return m_signal_indexing_progress; }

    /**
     * @brief Signal bei Abschluss der Indizierung (Gesamtanzahl Symbole, Gesamtanzahl Referenzen).
     * @return Signal-Objekt.
     */
    sigc::signal<void(size_t, size_t)> signal_indexing_finished() { return m_signal_indexing_finished; }

#ifdef DEBUG_AST_DUMP
    void dump_ast_debug_info(CXTranslationUnit tu, CXCursor cursor, const std::string& mode_name, const std::string& file, int line, int col);
#endif

private:
    /**
     * @brief Holt eine gecachte Translation Unit für die synchrone GUI-Navigation oder parst die Quelldatei neu via libclang.
     * @param file_path Pfad zur Datei.
     * @param file_content Aktueller Dateiinhalt im Puffer.
     * @return Gültige CXTranslationUnit oder nullptr bei Parse-Fehler.
     */
    CXTranslationUnit get_or_create_translation_unit(const std::string& file_path, const std::string& file_content);

    /**
     * @brief Löst zu einem Header die zugehörige C++-Quelldatei (.cpp/.cc) auf, falls vorhanden.
     * @param file_path Pfad der Datei.
     * @return Absoluter Pfad der zu analysierenden Quelldatei.
     */
    std::string resolve_source_file(const std::string& file_path);

    /**
     * @brief Liefert die für die Clang-Analyse erforderlichen Compiler-Flags und Include-Pfade als String-Vektor.
     * @return Vektor von Strings mit Compiler-Argumenten.
     */
    std::vector<std::string> get_compiler_args_strings();

    /**
     * @brief Sammelt rekursiv alle Quell- und Header-Dateien im Projektverzeichnis.
     * @return Liste absoluter Dateipfade.
     */
    std::vector<std::string> discover_project_files() const;

    /**
     * @brief Haupt-Arbeitsschleife des Hintergrund-Indexer-Threads.
     */
    void indexer_worker_loop();

    /**
     * @brief Analysiert eine einzelne Datei, traversiert ihren AST und speichert gefundene Referenzen im Index.
     * @param file_path Pfad der zu analysierenden Datei.
     * @param file_content Optionaler Pufferinhalt.
     */
    void index_single_file(const std::string& file_path, const std::string& file_content);

    /**
     * @brief Analysiert eine einzelne Datei mit einer angegebenen CXIndex-Instanz (für Multithreaded-Worker).
     * @param idx Dedizierte CXIndex-Instanz des Worker-Threads.
     * @param file_path Pfad der Datei.
     * @param file_content Optionaler Pufferinhalt.
     */
    void index_file_with_index(CXIndex idx, const std::string& file_path, const std::string& file_content);

    /**
     * @brief Liest eine Quelltextzeile effizient zur Kontextvorschau aus.
     * @param file_path Pfad zur Datei.
     * @param line_number 1-basierte Zeilennummer.
     * @return Zeilenausschnitt als std::string.
     */
    std::string extract_line_preview(const std::string& file_path, unsigned int line_number) const;

    CXIndex m_index;                                                    ///< libclang Index-Instanz für Navigation
    std::filesystem::path m_project_root;                               ///< Wurzelverzeichnis des Projekts
    std::unordered_map<std::string, CXTranslationUnit> m_translation_units; ///< Cache für Translation Units der GUI-Navigation
    std::mutex m_tu_mutex;                                              ///< Mutex zum Schutz von m_translation_units
    SymbolReferenceStore m_ref_store;                                   ///< Invertierter Referenzindex

    mutable std::mutex m_timestamps_mutex;                              ///< Mutex für Datei-Zeitstempel
    std::unordered_map<std::string, int64_t> m_file_timestamps;        ///< Erfasste Dateiänderungszeitpunkte (Datei -> Timestamp)

    // Asynchroner Worker & Task Queue
    struct IndexTask {
        enum class Type { FullProject, SingleFile };
        Type type = Type::SingleFile;
        std::string file_path;
        std::string file_content;
    };

    std::thread m_worker_thread;                                       ///< Hintergrund-Worker-Thread
    std::atomic<bool> m_stop_worker{false};                             ///< Stopp-Flag für den Worker-Thread
    std::atomic<bool> m_indexing_active{false};                         ///< Statusflag für laufende Indizierung
    std::queue<IndexTask> m_task_queue;                                 ///< Aufgaben-Warteschlange
    std::mutex m_queue_mutex;                                           ///< Mutex für die Aufgaben-Warteschlange
    std::condition_variable m_queue_cv;                                 ///< Bedingungsvariable für Worker-Aufweckung

    std::unordered_map<std::string, CXTranslationUnit> m_indexer_translation_units; ///< Dedizierter TU-Cache des Indexer-Threads
    std::mutex m_indexer_tu_mutex;                                      ///< Mutex zum Schutz des Indexer-TU-Caches
    sigc::signal<void(const std::string&, int)> m_signal_indexing_progress; ///< Signal für Fortschritt
    sigc::signal<void(size_t, size_t)> m_signal_indexing_finished;          ///< Signal für Abschluss
};