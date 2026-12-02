/**
 * @file EditorView.hpp
 * @brief Deklaration der Klasse EditorView für Quelltext-Tabs, GtkSourceView-Integration und Suchen/Ersetzen.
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

#include <gtkmm.h>
#include <gtksourceview/gtksource.h>
#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <filesystem>
#include <utility>
#include "gui/ClangNavigator.hpp"
#include "gui/ReferenceResultsView.hpp"

/**
 * @class EditorView
 * @brief Notebook-basierter Mehrdateien-Editor mit Syntax-Highlighting, Druckfunktion und Symbolnavigation.
 */
class EditorView : public Gtk::Box {
public:
    /**
     * @struct EditorTab
     * @brief Verwaltet die Benutzeroberfläche und Puffer eines geöffneten Editor-Reiters.
     */
    struct EditorTab {
        Gtk::ScrolledWindow scrolled_window;               ///< Scrollbereich für die Quelltextansicht
        GtkSourceBuffer* source_buffer = nullptr;          ///< Natives GtkSourceBuffer Handle
        Glib::RefPtr<Gtk::TextBuffer> text_buffer;         ///< Gtkmm C++ Wrapper für den TextBuffer
        Gtk::Widget* source_view_widget = nullptr;         ///< Eingebettetes GtkSourceView Widget
        std::string filepath;                              ///< Vollständiger Pfad zur geladenen Datei
        std::string filename;                              ///< Reiner Dateiname für die Reiterbeschriftung
        bool is_modified = false;                          ///< Flag für ungespeicherte Änderungen
        bool is_diff = false;                              ///< Flag für schreibgeschützten Diff-Viewer-Reiter
        Gtk::Box* header_box = nullptr;                    ///< Tab-Header-Container
        Gtk::Label* title_label = nullptr;                 ///< Beschriftungs-Label im Reiter
    };

    /**
     * @brief Konstruktor der EditorView-Klasse.
     * Initialisiert Notebook, Tastenkombinationen und Suchleiste.
     */
    EditorView();

    /**
     * @brief Standard-Destruktor.
     */
    virtual ~EditorView() = default;

    /**
     * @brief Öffnet eine Datei in einem neuen Reiter oder fokussiert diesen, falls bereits offen.
     * @param filepath Vollständiger Dateipfad.
     */
    void open_file(const std::string& filepath);

    /**
     * @brief Zeigt ein Git-Diff für eine Datei in einem schreibgeschützten Diff-Viewer-Reiter an.
     * @param filepath Pfad der Datei.
     * @param diff_content Diff-Inhalt im Unified Diff-Format.
     */
    void show_diff(const std::string& filepath, const std::string& diff_content);

    /**
     * @brief Speichert den Inhalt des aktuell aktiven Reiters auf die Festplatte.
     */
    void save_current_file();

    /**
     * @brief Speichert den aktuellen Reiter unter einem neuen Dateipfad.
     * @param new_filepath Zielpfad der neuen Datei.
     */
    void save_as_current_file(const std::string& new_filepath);

    /**
     * @brief Schließt den aktuell aktiven Reiter mit Nachfrage bei ungespeicherten Daten.
     */
    void close_current_tab();

    /**
     * @brief Liefert einen Pointer auf die Datenstruktur des aktiven Reiters.
     * @return Shared-Pointer auf den EditorTab oder nullptr, falls kein Tab offen ist.
     */
    std::shared_ptr<EditorTab> get_current_tab();

    /**
     * @brief Zeigt die Suchen- bzw. Ersetzen-Leiste an.
     * @param replace_mode true, um auch das Ersetzen-Eingabefeld anzuzeigen.
     */
    void show_search_bar(bool replace_mode);

    /**
     * @brief Blendet die Such- und Ersetzungsleiste aus und fokussiert den Quelltext.
     */
    void hide_search_bar();

    /**
     * @brief Prüft vor dem Schließen des Fensters auf ungespeicherte Reiter und zeigt Dialoge an.
     * @param callback Wird mit true aufgerufen, wenn das Fenster geschlossen werden darf.
     */
    void handle_window_close(std::function<void(bool should_close)> callback);

    /**
     * @brief Schließt alle offenen Reiter nach Bestätigung etwaiger ungespeicherter Änderungen.
     * @param callback Rückruffunktion mit Erfolgsstatus.
     */
    void close_all_tabs_with_prompt(std::function<void(bool should_close)> callback);

    /**
     * @brief Startet den Druckdialog für das aktive Dokument über Gtk::PrintOperation.
     */
    void print_document();

    /**
     * @brief Erzeugt ein PDF des Dokuments und öffnet es im externen Standard-Betrachter.
     */
    void preview_document();

    /**
     * @brief Prüft, ob mindestens ein geöffneter Tab ungespeicherte Änderungen aufweist.
     * @return true, wenn ungespeicherte Änderungen existieren.
     */
    bool has_unsaved_tabs() const;

    /**
     * @brief Prüft, ob derzeit mindestens ein Reiter geöffnet ist.
     * @return true, wenn mindestens ein Tab existiert.
     */
    bool has_open_tabs() const;

    /**
     * @brief Signal, das ausgelöst wird, wenn sich die Anzahl offener Tabs ändert.
     * @return Signal-Referenz mit einem bool-Parameter (has_open_tabs).
     */
    sigc::signal<void(bool)> signal_tabs_changed();

    /**
     * @brief Richtet Aktionen für die Quelltextnavigation (Go to Declaration/Implementation/References) ein.
     */
    void setup_editor_actions();

    /**
     * @brief Übergibt den Projektpfad an den internen ClangNavigator.
     * @param root Wurzelverzeichnis des Projekts.
     */
    void set_project_root(const std::filesystem::path& root);

    /**
     * @brief Liefert einen Zeiger auf den internen ClangNavigator.
     * @return Zeiger auf ClangNavigator oder nullptr.
     */
    ClangNavigator* get_clang_navigator() const { return m_ClangNavigator.get(); }

    /**
     * @brief Signal, das ausgelöst wird, wenn sich die aktive Datei/der aktive Tab ändert.
     * @return Signal-Referenz mit dem Dateipfad als String.
     */
    sigc::signal<void(const std::string&)> signal_active_file_changed();

    /**
     * @brief Liefert alle aktuell geöffneten Tabs als Paare von (Dateipfad, Pufferinhalt).
     * @return Vektor von Paaren (filepath, content).
     */
    std::vector<std::pair<std::string, std::string>> get_open_buffers() const;

    /**
     * @brief Führt an der aktuellen Cursorposition eine projektweite Referenzsuche durch (< 10 ms).
     * @return ReferenceSearchResult mit allen gefundenen Referenzen.
     */
    ReferenceSearchResult find_references_at_cursor();

    /**
     * @brief Zeigt die Liste der gefundenen Referenzen im unteren Panel an.
     * @param result Die darzustellenden Referenzergebnisse.
     */
    void show_reference_results(const ReferenceSearchResult& result);

    /**
     * @brief Blendet das Referenzsuchergebnis-Panel aus und leert die Trefferliste.
     */
    void hide_reference_results();

    /**
     * @brief Liefert das Referenz-Ergebnislisten-Widget.
     * @return Referenz auf ReferenceResultsView.
     */
    gui::ReferenceResultsView& get_reference_results_view() { return m_RefResultsView; }

    /**
     * @brief Liefert das Referenz-Ergebnislisten-Widget (const).
     * @return Konstante Referenz auf ReferenceResultsView.
     */
    const gui::ReferenceResultsView& get_reference_results_view() const { return m_RefResultsView; }
    
private:
    std::unique_ptr<ClangNavigator> m_ClangNavigator; ///< Instanz zur Symbolanalyse und Code-Navigation via libclang.
    Gtk::Paned m_EditorSplitPaned;                    ///< Splitter zwischen Quelltext-Notebook und Referenzergebnissen
    Gtk::Notebook m_Notebook;                         ///< Notebook-Widget zur Reiterverwaltung offener Dokumente.
    gui::ReferenceResultsView m_RefResultsView;       ///< Interaktives Panel zur Anzeige von Referenzsuchtreffern

    Gtk::Box m_SearchBox{Gtk::Orientation::VERTICAL, 5};         ///< Hauptcontainer für die Such- und Ersetzungsleiste.
    Gtk::Box m_SearchInputBox{Gtk::Orientation::HORIZONTAL, 5};  ///< Horizontale Box für Suchfeldeingabe und Navigationsbuttons.
    Gtk::Box m_ReplaceInputBox{Gtk::Orientation::HORIZONTAL, 5}; ///< Horizontale Box für Ersetzungsfeld und Ersetzungsaktionen.

    Glib::RefPtr<Gio::SimpleAction> m_action_goto_declaration;    ///< Aktion zum Anspringen der Deklaration eines Quelltextsymbols.
    Glib::RefPtr<Gio::SimpleAction> m_action_goto_implementation; ///< Aktion zum Anspringen der Definition/Implementierung eines Symbols.
    Glib::RefPtr<Gio::SimpleAction> m_action_find_references;     ///< Aktion zur projektweiten Referenzsuche am Cursor.

    Gtk::Entry m_SearchEntry;               ///< Eingabefeld für den zu suchenden Text.
    Gtk::Entry m_ReplaceEntry;              ///< Eingabefeld für den Ersetzungstext.
    Gtk::Button m_BtnFindNext{"Weitersuchen"};  ///< Schaltfläche zur Suche des nächsten Treffers.
    Gtk::Button m_BtnReplace{"Ersetzen"};       ///< Schaltfläche zum Ersetzen des aktuellen Treffers.
    Gtk::Button m_BtnReplaceAll{"Alle ersetzen"};///< Schaltfläche zum Ersetzen aller Vorkommen im Dokument.
    Gtk::Button m_BtnCloseSearch{"✕"};          ///< Schaltfläche zum Schließen der Suchleiste.
    Gtk::Label m_SearchStatusLabel{""};         ///< Statusmeldung für Suchtreffer oder Warnhinweise.

    bool m_ReplaceMode = false;             ///< Gibt an, ob der Ersetzungsbereich eingeblendet ist.
    std::vector<std::shared_ptr<EditorTab>> m_Tabs; ///< Liste aller gegenwärtig geöffneten Reiter und Dokumentenpuffer.

    sigc::signal<void(bool)> m_SignalTabsChanged; ///< Signal-Objekt zur Benachrichtigung bei Reiter-Statusänderungen.

    /**
     * @brief Schließt die Seite am angegebenen Notebook-Index.
     * @param page_index Index des Reiters.
     */
    void close_tab_at(int page_index);

    /**
     * @brief Aktualisiert den Reiter-Titel (z. B. Sternchen bei Modifikation).
     * @param tab Zeiger auf den betroffenen Tab.
     */
    void update_tab_title(const std::shared_ptr<EditorTab>& tab);

    /**
     * @brief Fragt bei ungespeicherten Daten nach Bestätigung vor dem Schließen eines Reiters.
     * @param tab Zeiger auf den zu schließenden Tab.
     */
    void request_close_tab(const std::shared_ptr<EditorTab>& tab);

    /**
     * @brief Entfernt den Reiter unwiderruflich aus dem Notebook und der Liste.
     * @param tab Zeiger auf den zu entfernenden Tab.
     */
    void close_tab_for_real(const std::shared_ptr<EditorTab>& tab);

    /**
     * @brief Schreibt den Pufferinhalt eines Tabs in dessen Datei.
     * @param tab Zu speichernder Tab.
     */
    void save_tab_file(const std::shared_ptr<EditorTab>& tab);

    /**
     * @brief Löst das Signal für Änderungen an der Reiteranzahl aus.
     */
    void notify_tabs_changed();

    /**
     * @brief Passt aktionsspezifische Sensitivitäten an den aktuellen Dateityp an (z. B. C++-Navigation).
     * @param file_path Pfad der aktuell fokussierten Datei.
     */
    void update_file_context(const std::string& file_path);

    /**
     * @brief Führt den nächsten Suchschritt im aktiven Dokument aus.
     */
    void on_search_next();

    /**
     * @brief Ersetzt den aktuellen Treffer durch die Zeichenkette im Ersetzen-Feld.
     */
    void on_replace_current();

    /**
     * @brief Ersetzt alle Vorkommen im aktiven Dokument.
     */
    void on_replace_all();
    
    sigc::signal<void(const std::string&)> m_SignalActiveFileChanged; ///< Signal-Objekt zur Benachrichtigung bei Wechsel der aktiven Datei.
};
