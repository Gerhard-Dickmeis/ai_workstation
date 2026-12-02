/**
 * @file ReferenceResultsView.hpp
 * @brief Deklaration des interaktiven Widgets ReferenceResultsView zur Anzeige und Navigation von Symbolreferenzen.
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
#include <string>
#include <vector>
#include <sigc++/sigc++.h>
#include "gui/ClangNavigator.hpp"

namespace gui {

/**
 * @class ReferenceResultsView
 * @brief Einklappbares GTK4-Panel zur hierarchischen Darstellung gefundener Symbolreferenzen mit schneller Tastaturnavigation.
 */
class ReferenceResultsView : public Gtk::Box {
public:
    /**
     * @brief Konstruktor der ReferenceResultsView-Klasse.
     * Richtet Header, TreeView, Spalten und Tastatur-Controller ein.
     */
    ReferenceResultsView();

    /**
     * @brief Standard-Destruktor.
     */
    ~ReferenceResultsView() override = default;

    /**
     * @brief Befüllt das Widget mit den gefundenen Referenzen eines Symbols und blendet das Panel ein.
     * @param results Suchergebnisstruktur mit Symbolname und Referenzliste.
     */
    void set_results(const ReferenceSearchResult& results);

    /**
     * @brief Leert die Trefferliste und blendet das Panel aus.
     */
    void clear_results();

    /**
     * @brief Signal, das beim Auswählen/Aktivieren eines Referenztreffers ausgelöst wird.
     * @return Signal-Objekt mit Parametern: Dateipfad (std::string), Zeile (int), Spalte (int).
     */
    sigc::signal<void(const std::string&, int, int)> signal_reference_selected() {
        return m_signal_reference_selected;
    }

    /**
     * @brief Signal, das ausgelöst wird, wenn der Benutzer das Panel schließen möchte (z. B. via Schließen-Button oder Esc).
     * @return Signal-Objekt ohne Parameter.
     */
    sigc::signal<void()> signal_close_requested() {
        return m_signal_close_requested;
    }

private:
    /**
     * @struct ModelColumns
     * @brief Spaltendefinition für das hierarchische Gtk::TreeStore-Datenmodell.
     */
    struct ModelColumns : public Gtk::TreeModel::ColumnRecord {
        ModelColumns() {
            add(m_col_location);
            add(m_col_kind);
            add(m_col_preview);
            add(m_col_filepath);
            add(m_col_line);
            add(m_col_column);
            add(m_col_is_group);
        }

        Gtk::TreeModelColumn<Glib::ustring> m_col_location; ///< Dateiname oder Zeilen-/Spaltenangabe
        Gtk::TreeModelColumn<Glib::ustring> m_col_kind;     ///< Art der Referenz (Aufruf, Typ, Definition, etc.)
        Gtk::TreeModelColumn<Glib::ustring> m_col_preview;  ///< Kontext-Codezeilenvorschau
        Gtk::TreeModelColumn<Glib::ustring> m_col_filepath; ///< Absoluter Dateipfad des Treffers
        Gtk::TreeModelColumn<int> m_col_line;               ///< Zeilennummer (1-basiert)
        Gtk::TreeModelColumn<int> m_col_column;             ///< Spaltennummer (1-basiert)
        Gtk::TreeModelColumn<bool> m_col_is_group;          ///< True, wenn der Knoten ein Datei-Gruppenkopf ist
    };

    /**
     * @brief Aktiviert die aktuell im TreeView ausgewählte Zeile (springt zum Code oder klappt Gruppe auf/zu).
     */
    void activate_selected_row();

    ModelColumns m_Columns;                                   ///< Spaltendefinitionen für das Datenmodell
    Glib::RefPtr<Gtk::TreeStore> m_TreeModel;                 ///< Hierarchisches Datenmodell für Datei- und Trefferknoten
    Gtk::TreeView m_TreeView;                                 ///< TreeView-Widget zur interaktiven Darstellung
    Gtk::ScrolledWindow m_ScrolledWindow;                     ///< Scrollbereich für die Ergebnisliste

    Gtk::Box m_HeaderBox{Gtk::Orientation::HORIZONTAL, 6};    ///< Kopfleiste mit Trefferzählung und Schließen-Schaltfläche
    Gtk::Label m_TitleLabel{""};                              ///< Label zur Anzeige des Symbolnamens und der Trefferanzahl
    Gtk::Button m_BtnClose{"✕"};                              ///< Schaltfläche zum Schließen des Panels

    Gtk::TreeViewColumn* m_ColLocation{nullptr};              ///< Spalte für Position / Dateigruppe
    Gtk::TreeViewColumn* m_ColKind{nullptr};                  ///< Spalte für Referenzart
    Gtk::TreeViewColumn* m_ColPreview{nullptr};               ///< Spalte für Quellcodevorschau

    sigc::signal<void(const std::string&, int, int)> m_signal_reference_selected; ///< Signal bei Trefferauswahl
    sigc::signal<void()> m_signal_close_requested;                                 ///< Signal bei Schließanforderung
};

} // namespace gui