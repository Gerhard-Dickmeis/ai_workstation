/**
 * @file ReferenceResultsView.cpp
 * @brief Implementierung des interaktiven Widgets ReferenceResultsView zur Anzeige von Symbolreferenzen.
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
#include "gui/ReferenceResultsView.hpp"
#include "core/I18n.h"
#include <filesystem>
#include <unordered_map>

namespace gui {

namespace {

/**
 * @brief Wandelt das Enum ReferenceKind in eine lesbare Beschreibung um.
 * @param[in] kind Referenztyp.
 * @return Textuelle Beschreibung als std::string.
 */
std::string reference_kind_to_string(ReferenceKind kind) {
    switch (kind) {
        case ReferenceKind::Declaration: return _("Deklaration");
        case ReferenceKind::Definition:  return _("Definition");
        case ReferenceKind::Call:        return _("Aufruf");
        case ReferenceKind::TypeRef:     return _("Typverwendung");
        case ReferenceKind::Read:        return _("Lesend");
        case ReferenceKind::Write:       return _("Schreibend");
        case ReferenceKind::Other:
        default:                         return _("Referenz");
    }
}

} // anonymer Namespace

/**
 * @brief Konstruktor der ReferenceResultsView-Klasse.
 * Initialisiert Layout, Header, TreeView, Renderer und Tastatur-Shortcuts.
 */
ReferenceResultsView::ReferenceResultsView()
    : Gtk::Box(Gtk::Orientation::VERTICAL, 2) {
    set_name("ReferenceResultsView");

    // 1. Header-Bereich
    m_HeaderBox.set_margin_start(8);
    m_HeaderBox.set_margin_end(8);
    m_HeaderBox.set_margin_top(4);
    m_HeaderBox.set_margin_bottom(4);

    m_TitleLabel.set_use_markup(true);
    m_TitleLabel.set_halign(Gtk::Align::START);
    m_TitleLabel.set_hexpand(true);

    m_BtnClose.set_has_frame(false);
    m_BtnClose.set_tooltip_text(_("Referenzliste schließen (Esc)"));
    m_BtnClose.signal_clicked().connect([this]() {
        clear_results();
        m_signal_close_requested.emit();
    });

    m_HeaderBox.append(m_TitleLabel);
    m_HeaderBox.append(m_BtnClose);
    append(m_HeaderBox);

    // 2. TreeView und hierarchisches Datenmodell
    m_TreeModel = Gtk::TreeStore::create(m_Columns);
    m_TreeView.set_model(m_TreeModel);
    m_TreeView.set_headers_visible(true);
    m_TreeView.set_enable_search(true);
    m_TreeView.set_search_column(m_Columns.m_col_location);
    m_TreeView.set_activate_on_single_click(true);
    m_TreeView.set_tooltip_text(_("Referenzliste: Doppelklick oder Enter springt zur Quelltextposition (Esc zum Schließen)"));

    // Spalte 1: Symbol / Position
    auto renderer_loc = Gtk::manage(new Gtk::CellRendererText());
    int col_loc_idx = m_TreeView.append_column(_("Position / Datei"), *renderer_loc);
    m_ColLocation = m_TreeView.get_column(col_loc_idx - 1);
    if (m_ColLocation) {
        m_ColLocation->set_resizable(true);
        m_ColLocation->set_min_width(220);
        m_ColLocation->set_cell_data_func(*renderer_loc, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto row = *iter;
            bool is_group = row[m_Columns.m_col_is_group];
            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (text_renderer) {
                text_renderer->property_text() = row[m_Columns.m_col_location];
                text_renderer->property_weight() = is_group ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL;
                text_renderer->property_foreground() = is_group ? "#3584e4" : "";
            }
        });
    }

    // Spalte 2: Art des Vorkommens
    auto renderer_kind = Gtk::manage(new Gtk::CellRendererText());
    int col_kind_idx = m_TreeView.append_column(_("Art"), *renderer_kind);
    m_ColKind = m_TreeView.get_column(col_kind_idx - 1);
    if (m_ColKind) {
        m_ColKind->set_resizable(true);
        m_ColKind->set_min_width(110);
        m_ColKind->set_cell_data_func(*renderer_kind, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto row = *iter;
            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (text_renderer) {
                text_renderer->property_text() = row[m_Columns.m_col_kind];
                text_renderer->property_foreground() = "#8e8e8e";
            }
        });
    }

    // Spalte 3: Code-Vorschau
    auto renderer_preview = Gtk::manage(new Gtk::CellRendererText());
    renderer_preview->property_family() = "Monospace";
    int col_prev_idx = m_TreeView.append_column(_("Code-Ausschnitt"), *renderer_preview);
    m_ColPreview = m_TreeView.get_column(col_prev_idx - 1);
    if (m_ColPreview) {
        m_ColPreview->set_resizable(true);
        m_ColPreview->set_cell_data_func(*renderer_preview, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto row = *iter;
            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (text_renderer) {
                text_renderer->property_text() = row[m_Columns.m_col_preview];
            }
        });
    }

    // Zeilen-Aktivierung (Klick oder Enter)
    m_TreeView.signal_row_activated().connect([this](const Gtk::TreeModel::Path&, Gtk::TreeViewColumn*) {
        activate_selected_row();
    });

    // Tastaturnavigation via EventControllerKey (Esc schließt, Enter aktiviert)
    auto key_controller = Gtk::EventControllerKey::create();
    key_controller->signal_key_pressed().connect([this](guint keyval, guint, Gdk::ModifierType) {
        if (keyval == GDK_KEY_Escape) {
            clear_results();
            m_signal_close_requested.emit();
            return true;
        }
        if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
            activate_selected_row();
            return true;
        }
        return false;
    }, false);
    m_TreeView.add_controller(key_controller);

    // 3. ScrolledWindow einbetten (GTK4 set_child)
    m_ScrolledWindow.set_child(m_TreeView);
    m_ScrolledWindow.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    m_ScrolledWindow.set_vexpand(true);
    m_ScrolledWindow.set_hexpand(true);
    append(m_ScrolledWindow);

    set_size_request(-1, 140);
}

/**
 * @brief Aktiviert die selektierte Zeile (klappt Gruppen auf/zu oder löst das Sprung-Signal aus).
 */
void ReferenceResultsView::activate_selected_row() {
    auto selection = m_TreeView.get_selection();
    if (!selection) return;
    auto iter = selection->get_selected();
    if (!iter) return;

    auto row = *iter;
    bool is_group = row[m_Columns.m_col_is_group];
    if (is_group) {
        auto path = m_TreeModel->get_path(iter);
        if (m_TreeView.row_expanded(path)) {
            m_TreeView.collapse_row(path);
        } else {
            m_TreeView.expand_row(path, false);
        }
    } else {
        Glib::ustring file_ustr = row[m_Columns.m_col_filepath];
        int line = row[m_Columns.m_col_line];
        int col = row[m_Columns.m_col_column];
        m_signal_reference_selected.emit(file_ustr.raw(), line, col);
    }
}

/**
 * @brief Befüllt die Ergebnisliste mit den gefundenen Referenzen und gruppiert diese nach Datei.
 * @param[in] results Suchergebnis-Struktur aus ClangNavigator.
 */
void ReferenceResultsView::set_results(const ReferenceSearchResult& results) {
    m_TreeModel->clear();

    std::string sym = results.symbol_name.empty() ? _("Symbol") : Glib::Markup::escape_text(results.symbol_name);
    if (results.references.empty()) {
        m_TitleLabel.set_markup(Glib::ustring::compose(_("Keine Referenzen für ’<b>%1</b>’ gefunden."), sym));
        set_visible(true);
        return;
    }

    m_TitleLabel.set_markup(Glib::ustring::compose(
        _("<b>%1</b> Referenz(en) für ’<b>%2</b>’"),
        results.references.size(),
        sym
    ));

    // Anzahl der Treffer je Datei vorab ermitteln
    std::unordered_map<std::string, size_t> file_counts;
    for (const auto& ref : results.references) {
        file_counts[ref.file_path]++;
    }

    std::string last_file = "";
    Gtk::TreeModel::iterator file_group_iter;

    for (const auto& ref : results.references) {
        // Neuer Gruppenkopf bei Dateiwechsel
        if (ref.file_path != last_file) {
            last_file = ref.file_path;
            file_group_iter = m_TreeModel->append();
            auto row = *file_group_iter;
            std::filesystem::path p(ref.file_path);
            std::string filename = p.filename().string();
            size_t count = file_counts[ref.file_path];
            row[m_Columns.m_col_location] = Glib::ustring::compose(_("%1 (%2 Treffer)"), filename, count);
            row[m_Columns.m_col_kind] = "";
            row[m_Columns.m_col_preview] = ref.file_path;
            row[m_Columns.m_col_filepath] = ref.file_path;
            row[m_Columns.m_col_line] = 0;
            row[m_Columns.m_col_column] = 0;
            row[m_Columns.m_col_is_group] = true;
        }

        // Treffer als Kindknoten der aktuellen Datei anhängen
        auto child_iter = m_TreeModel->append(file_group_iter->children());
        auto row = *child_iter;
        row[m_Columns.m_col_location] = Glib::ustring::compose(_("Zeile %1, Spalte %2"), ref.line, ref.column);
        row[m_Columns.m_col_kind] = reference_kind_to_string(ref.kind);
        row[m_Columns.m_col_preview] = ref.line_preview;
        row[m_Columns.m_col_filepath] = ref.file_path;
        row[m_Columns.m_col_line] = ref.line;
        row[m_Columns.m_col_column] = ref.column;
        row[m_Columns.m_col_is_group] = false;
    }

    m_TreeView.expand_all();
    set_visible(true);

    // Initial ersten Treffereintrag fokussieren
    auto children = m_TreeModel->children();
    if (!children.empty()) {
        auto first_group = children.begin();
        if (!first_group->children().empty()) {
            m_TreeView.get_selection()->select(first_group->children().begin());
        } else {
            m_TreeView.get_selection()->select(first_group);
        }
    }
    m_TreeView.grab_focus();
}

/**
 * @brief Leert die Trefferliste und blendet das Widget aus.
 */
void ReferenceResultsView::clear_results() {
    m_TreeModel->clear();
    m_TitleLabel.set_text("");
    set_visible(false);
}

} // namespace gui
