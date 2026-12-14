/**
 * @file EditorView.cpp
 * @brief Implementierung der Klasse EditorView für Reiterverwaltung, GtkSourceView, Suchen/Ersetzen und Referenzsuche.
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

#include <gtk/gtk.h>
#include "gui/EditorView.hpp"
#include <glibmm/ustring.h>
#include "gui/ClangNavigator.hpp"
#include "core/LogManager.h"
#include "core/I18n.h"
#include <glibmm/fileutils.h>
#include <glibmm/miscutils.h>
#include <iostream>
#include <fstream>
#include <cmath>
#include <filesystem>
#include <algorithm>

namespace {

/**
 * @brief Prüft anhand der Dateiendung, ob es sich um eine C/C++-Quelldatei oder einen Header handelt.
 * @param[in] filepath Zu prüfender Dateipfad.
 * @return true, falls es sich um eine C++ Quell- oder Headerdatei handelt.
 */
bool is_cpp_source_file(const std::string& filepath) {
    std::filesystem::path p(filepath);
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(::tolower(c));
    });

    return ext == ".cpp" || ext == ".cc" || ext == ".cxx" || 
           ext == ".hpp" || ext == ".h" || ext == ".hxx" || ext == ".hh";
}

} // anonymer Namespace

/**
 * @brief Konstruktor der EditorView-Klasse.
 * Richtet Notebook, Suchleiste und globale Tastatur-Controller ein.
 */
EditorView::EditorView() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
    m_Notebook.set_scrollable(true);
    m_Notebook.set_show_border(false);
    m_Notebook.set_hexpand(true);
    m_Notebook.set_vexpand(true);

    // Splitter zwischen Notebook und ReferenceResultsView
    m_EditorSplitPaned.set_orientation(Gtk::Orientation::VERTICAL);
    m_EditorSplitPaned.set_hexpand(true);
    m_EditorSplitPaned.set_vexpand(true);
    m_EditorSplitPaned.set_start_child(m_Notebook);
    m_EditorSplitPaned.set_end_child(m_RefResultsView);
    m_RefResultsView.set_visible(false);

    // Split-Container und Suchbox zum Hauptcontainer hinzufügen
    append(m_EditorSplitPaned);
    append(m_SearchBox);

    // Signalverknüpfung der Referenzergebnisliste: Klick springt direkt in Quellcode
    m_RefResultsView.signal_reference_selected().connect([this](const std::string& filepath, int line, int col) {
        open_file(filepath);
        auto target_tab = get_current_tab();
        if (target_tab && target_tab->text_buffer && target_tab->source_view_widget) {
            Glib::signal_idle().connect([target_tab, line, col]() {
                if (!target_tab || !target_tab->text_buffer || !target_tab->source_view_widget) {
                    return false;
                }
                Gtk::TextIter start_iter = target_tab->text_buffer->get_iter_at_line(std::max(0, line - 1));
                int target_col = std::max(0, col - 1);
                for (int i = 0; i < target_col && !start_iter.ends_line(); ++i) {
                    start_iter.forward_char();
                }

                Gtk::TextIter end_iter = start_iter;
                end_iter.forward_word_end();
                target_tab->text_buffer->select_range(start_iter, end_iter);

                GtkTextView* gtk_tv = GTK_TEXT_VIEW(target_tab->source_view_widget->gobj());
                gtk_text_view_scroll_to_iter(
                    gtk_tv,
                    start_iter.gobj(),
                    0.0,
                    TRUE,
                    0.0,
                    0.5
                );

                target_tab->source_view_widget->grab_focus();
                return false;
            });
        }
    });

    m_RefResultsView.signal_close_requested().connect([this]() {
        hide_reference_results();
        auto tab = get_current_tab();
        if (tab && tab->source_view_widget) {
            tab->source_view_widget->grab_focus();
        }
    });

    // Automatisches Aktualisieren bei Tab-Wechsel
    m_Notebook.signal_switch_page().connect([this](Gtk::Widget* /*page*/, guint page_num) {
        std::string current_path = "";
        if (page_num < m_Tabs.size()) {
            auto tab = m_Tabs[page_num];
            if (tab) {
                current_path = tab->filepath;
                update_file_context(current_path);
            } else {
                update_file_context("");
            }
        } else {
            update_file_context("");
        }
        m_SignalActiveFileChanged.emit(current_path);
    }, false);

    // Layout der Haupt-Suchbox konfigurieren
    m_SearchBox.set_orientation(Gtk::Orientation::VERTICAL);
    m_SearchBox.set_spacing(6);
    m_SearchBox.set_margin_start(8);
    m_SearchBox.set_margin_end(8);
    m_SearchBox.set_margin_top(6);
    m_SearchBox.set_margin_bottom(6);
    m_SearchBox.set_hexpand(true);
    m_SearchBox.set_vexpand(false);
    m_SearchBox.set_name("SearchBox");

    // Suchen-Zeile (horizontal)
    m_SearchInputBox.set_orientation(Gtk::Orientation::HORIZONTAL);
    m_SearchInputBox.set_spacing(6);
    m_SearchInputBox.set_hexpand(true);

    m_SearchEntry.set_placeholder_text(_("Suchen nach..."));
    m_SearchEntry.set_tooltip_text(_("Suchbegriff eingeben (Enter = Weitersuchen, Esc = Schließen)"));
    m_SearchEntry.set_hexpand(true);
    m_SearchEntry.set_size_request(240, -1);
    m_SearchEntry.signal_activate().connect(sigc::mem_fun(*this, &EditorView::on_search_next));

    m_BtnFindNext.set_label(_("Weitersuchen"));
    m_BtnFindNext.set_tooltip_text(_("Nächstes Vorkommen des Suchbegriffs suchen (Enter)"));
    m_BtnFindNext.signal_clicked().connect(sigc::mem_fun(*this, &EditorView::on_search_next));

    m_SearchStatusLabel.set_margin_start(6);
    m_SearchStatusLabel.set_margin_end(6);

    m_BtnCloseSearch.set_label("✕");
    m_BtnCloseSearch.set_has_frame(false);
    m_BtnCloseSearch.set_tooltip_text(_("Suchleiste schließen (Esc)"));
    m_BtnCloseSearch.signal_clicked().connect(sigc::mem_fun(*this, &EditorView::hide_search_bar));

    m_SearchInputBox.append(m_SearchEntry);
    m_SearchInputBox.append(m_BtnFindNext);
    m_SearchInputBox.append(m_SearchStatusLabel);
    m_SearchInputBox.append(m_BtnCloseSearch);

    // Ersetzen-Zeile (horizontal)
    m_ReplaceInputBox.set_orientation(Gtk::Orientation::HORIZONTAL);
    m_ReplaceInputBox.set_spacing(6);
    m_ReplaceInputBox.set_hexpand(true);

    m_ReplaceEntry.set_placeholder_text(_("Ersetzen durch..."));
    m_ReplaceEntry.set_tooltip_text(_("Ersetzungstext eingeben"));
    m_ReplaceEntry.set_hexpand(true);
    m_ReplaceEntry.set_size_request(240, -1);
    m_ReplaceEntry.signal_activate().connect(sigc::mem_fun(*this, &EditorView::on_replace_current));

    m_BtnReplace.set_label(_("Ersetzen"));
    m_BtnReplace.set_tooltip_text(_("Aktuell markiertes Vorkommen ersetzen"));
    m_BtnReplace.signal_clicked().connect(sigc::mem_fun(*this, &EditorView::on_replace_current));

    m_BtnReplaceAll.set_label(_("Alle ersetzen"));
    m_BtnReplaceAll.set_tooltip_text(_("Alle Vorkommen des Suchbegriffs im Dokument ersetzen"));
    m_BtnReplaceAll.signal_clicked().connect(sigc::mem_fun(*this, &EditorView::on_replace_all));

    m_ReplaceInputBox.append(m_ReplaceEntry);
    m_ReplaceInputBox.append(m_BtnReplace);
    m_ReplaceInputBox.append(m_BtnReplaceAll);

    // Beide Zeilen zur SearchBox hinzufügen
    m_SearchBox.append(m_SearchInputBox);
    m_SearchBox.append(m_ReplaceInputBox);

    m_SearchBox.set_visible(false);

    auto key_controller = Gtk::EventControllerKey::create();
    key_controller->signal_key_pressed().connect([this](guint keyval, guint, Gdk::ModifierType state) {
        bool ctrl = (static_cast<unsigned int>(state & Gdk::ModifierType::CONTROL_MASK) != 0);
        bool shift = (static_cast<unsigned int>(state & Gdk::ModifierType::SHIFT_MASK) != 0);

        if (shift && keyval == GDK_KEY_F12) {
            find_references_at_cursor();
            return true;
        }

        if (ctrl) {
            if (keyval == GDK_KEY_f || keyval == GDK_KEY_F) {
                show_search_bar(false);
                return true;
            } else if (keyval == GDK_KEY_r || keyval == GDK_KEY_R) {
                show_search_bar(true);
                return true;
            } else if (keyval == GDK_KEY_s || keyval == GDK_KEY_S) {
                save_current_file();
                return true;
            } else if (keyval == GDK_KEY_w || keyval == GDK_KEY_W) {
                close_current_tab();
                return true;
            }
        } else if (keyval == GDK_KEY_Escape) {
            if (m_RefResultsView.get_visible()) {
                hide_reference_results();
                return true;
            }
            if (m_SearchBox.get_visible()) {
                hide_search_bar();
                return true;
            }
        }
        return false;
    }, false);

    add_controller(key_controller);
    setup_editor_actions();
}

/**
 * @brief Ermittelt den aktiven Tab im Notebook.
 * @return Shared-Pointer auf den Tab oder nullptr.
 */
std::shared_ptr<EditorView::EditorTab> EditorView::get_current_tab() {
    int page = m_Notebook.get_current_page();
    if (page < 0 || page >= static_cast<int>(m_Tabs.size())) return nullptr;
    return m_Tabs[page];
}

/**
 * @brief Gibt an, ob aktuell mindestens ein Tab geöffnet ist.
 * @return true, wenn Tabs existieren.
 */
bool EditorView::has_open_tabs() const {
    return !m_Tabs.empty();
}

/**
 * @brief Liefert das Signal für Statusänderungen der Reiteranzahl.
 * @return Signal-Objekt.
 */
sigc::signal<void(bool)> EditorView::signal_tabs_changed() {
    return m_SignalTabsChanged;
}

/**
 * @brief Benachrichtigt Abonnenten über geänderte Tab-Verfügbarkeit.
 */
void EditorView::notify_tabs_changed() {
    m_SignalTabsChanged.emit(has_open_tabs());
}

/**
 * @brief Lädt eine Datei in einen Reiter oder aktiviert ihn, falls bereits geladen.
 * @param[in] filepath Zu öffnender Dateipfad.
 */
void EditorView::open_file(const std::string& filepath) {
    std::filesystem::path target_path;
    try {
        target_path = std::filesystem::absolute(filepath).lexically_normal();
    } catch (...) {
        target_path = filepath;
    }

    for (size_t i = 0; i < m_Tabs.size(); ++i) {
        if (m_Tabs[i]->is_diff) continue;

        std::filesystem::path tab_path;
        try {
            tab_path = std::filesystem::absolute(m_Tabs[i]->filepath).lexically_normal();
        } catch (...) {
            tab_path = m_Tabs[i]->filepath;
        }

        if (tab_path == target_path) {
            m_Notebook.set_current_page(static_cast<int>(i));
            
            auto tab = m_Tabs[i];
            if (tab && tab->source_buffer) {
                try {
                    std::string content = Glib::file_get_contents(filepath);
                    gtk_text_buffer_set_text(GTK_TEXT_BUFFER(tab->source_buffer), content.c_str(), content.length());
                    tab->is_modified = false;
                    update_tab_title(tab);
                } catch (...) {}
            }
            update_file_context(filepath);
            m_SignalActiveFileChanged.emit(filepath);
            return;
        }
    }

    std::string content;
    try {
        content = Glib::file_get_contents(filepath);
    } catch (const Glib::Error& ex) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << Glib::ustring::compose(_("[!] Konnte Datei nicht lesen: %1"), ex.what()) << std::endl;
        return;
    }

    GtkSourceLanguageManager* lang_manager = gtk_source_language_manager_get_default();
    GtkSourceLanguage* lang = gtk_source_language_manager_guess_language(lang_manager, filepath.c_str(), NULL);

    GtkSourceBuffer* source_buffer = nullptr;
    if (lang) {
        source_buffer = gtk_source_buffer_new_with_language(lang);
        gtk_source_buffer_set_highlight_syntax(source_buffer, TRUE);
    } else {
        source_buffer = gtk_source_buffer_new(NULL);
    }

    gtk_text_buffer_set_text(GTK_TEXT_BUFFER(source_buffer), content.c_str(), content.length());

    GtkWidget* source_view_widget = gtk_source_view_new_with_buffer(source_buffer);

    auto tab = std::make_shared<EditorTab>();
    tab->filepath = filepath;
    tab->filename = Glib::path_get_basename(filepath);
    tab->source_buffer = source_buffer;
    tab->text_buffer = Glib::wrap(GTK_TEXT_BUFFER(source_buffer));
    tab->source_view_widget = Glib::wrap(GTK_WIDGET(source_view_widget));
    tab->is_diff = false;

    GtkTextView* gtk_tv = GTK_TEXT_VIEW(source_view_widget);
    gtk_text_view_set_editable(gtk_tv, TRUE);
    gtk_text_view_set_monospace(gtk_tv, TRUE);
    gtk_source_view_set_show_line_numbers(GTK_SOURCE_VIEW(source_view_widget), TRUE);
    gtk_source_view_set_auto_indent(GTK_SOURCE_VIEW(source_view_widget), TRUE);
    gtk_source_view_set_tab_width(GTK_SOURCE_VIEW(source_view_widget), 4);
    gtk_text_view_set_left_margin(gtk_tv, 10);
    gtk_text_view_set_right_margin(gtk_tv, 10);
    gtk_text_view_set_top_margin(gtk_tv, 8);
    gtk_text_view_set_bottom_margin(gtk_tv, 8);

    // Kontextmenü anlegen bzw. erweitern
    GMenuModel* existing_extra = gtk_text_view_get_extra_menu(gtk_tv);
    GMenu* native_menu = nullptr;
    if (existing_extra && G_IS_MENU(existing_extra)) {
        native_menu = G_MENU(existing_extra);
    } else {
        native_menu = g_menu_new();
        gtk_text_view_set_extra_menu(gtk_tv, G_MENU_MODEL(native_menu));
        g_object_unref(native_menu);
    }

    if (native_menu) {
        g_menu_append(native_menu, _("Gehe nach Deklaration"), "editor.go-to-declaration");
        g_menu_append(native_menu, _("Gehe nach Implementation"), "editor.go-to-implementation");
        g_menu_append(native_menu, _("Alle Referenzen suchen (Shift+F12)"), "editor.find-references");
    }

    tab->scrolled_window.set_child(*tab->source_view_widget);
    tab->scrolled_window.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    tab->scrolled_window.set_vexpand(true);
    tab->scrolled_window.set_hexpand(true);

    tab->text_buffer->signal_changed().connect([tab, this]() {
        if (!tab->is_modified && !tab->is_diff) {
            tab->is_modified = true;
            update_tab_title(tab);
        }
    });

    tab->header_box = Gtk::manage(new Gtk::Box(Gtk::Orientation::HORIZONTAL, 6));
    tab->title_label = Gtk::manage(new Gtk::Label(tab->filename));
    tab->title_label->set_tooltip_text(tab->filepath);
    auto close_btn = Gtk::manage(new Gtk::Button());
    close_btn->set_label("✕");
    close_btn->set_has_frame(false);
    close_btn->set_tooltip_text(_("Reiter schließen (Strg+W)"));

    tab->header_box->append(*(tab->title_label));
    tab->header_box->append(*close_btn);

    close_btn->signal_clicked().connect([this, tab]() {
        request_close_tab(tab);
    });

    m_Tabs.push_back(tab);
    m_Notebook.append_page(tab->scrolled_window, *(tab->header_box));
    m_Notebook.set_current_page(m_Notebook.get_n_pages() - 1);

    notify_tabs_changed();
    update_file_context(filepath);
    m_SignalActiveFileChanged.emit(filepath);
}

/**
 * @brief Zeigt ein Git-Diff für eine Datei in einem schreibgeschützten Diff-Viewer-Reiter an.
 * @param filepath Pfad der Datei.
 * @param diff_content Diff-Inhalt im Unified Diff-Format.
 */
void EditorView::show_diff(const std::string& filepath, const std::string& diff_content) {
    std::string diff_id = "diff://" + filepath;

    for (size_t i = 0; i < m_Tabs.size(); ++i) {
        if (m_Tabs[i]->filepath == diff_id) {
            m_Notebook.set_current_page(static_cast<int>(i));
            auto tab = m_Tabs[i];
            if (tab && tab->source_buffer) {
                gtk_text_buffer_set_text(GTK_TEXT_BUFFER(tab->source_buffer), diff_content.c_str(), diff_content.length());
            }
            return;
        }
    }

    GtkSourceLanguageManager* lang_manager = gtk_source_language_manager_get_default();
    GtkSourceLanguage* lang = gtk_source_language_manager_get_language(lang_manager, "diff");

    GtkSourceBuffer* source_buffer = nullptr;
    if (lang) {
        source_buffer = gtk_source_buffer_new_with_language(lang);
        gtk_source_buffer_set_highlight_syntax(source_buffer, TRUE);
    } else {
        source_buffer = gtk_source_buffer_new(NULL);
    }

    gtk_text_buffer_set_text(GTK_TEXT_BUFFER(source_buffer), diff_content.c_str(), diff_content.length());

    GtkWidget* source_view_widget = gtk_source_view_new_with_buffer(source_buffer);
    GtkTextView* gtk_tv = GTK_TEXT_VIEW(source_view_widget);
    gtk_text_view_set_editable(gtk_tv, FALSE);
    gtk_text_view_set_monospace(gtk_tv, TRUE);
    gtk_source_view_set_show_line_numbers(GTK_SOURCE_VIEW(source_view_widget), TRUE);
    gtk_source_view_set_auto_indent(GTK_SOURCE_VIEW(source_view_widget), FALSE);
    gtk_source_view_set_tab_width(GTK_SOURCE_VIEW(source_view_widget), 4);
    gtk_text_view_set_left_margin(gtk_tv, 10);
    gtk_text_view_set_right_margin(gtk_tv, 10);
    gtk_text_view_set_top_margin(gtk_tv, 8);
    gtk_text_view_set_bottom_margin(gtk_tv, 8);

    auto tab = std::make_shared<EditorTab>();
    tab->filepath = diff_id;
    tab->filename = std::string(_("Diff: ")) + Glib::path_get_basename(filepath);
    tab->source_buffer = source_buffer;
    tab->text_buffer = Glib::wrap(GTK_TEXT_BUFFER(source_buffer));
    tab->source_view_widget = Glib::wrap(GTK_WIDGET(source_view_widget));
    tab->is_modified = false;
    tab->is_diff = true;

    tab->scrolled_window.set_child(*tab->source_view_widget);
    tab->scrolled_window.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    tab->scrolled_window.set_vexpand(true);
    tab->scrolled_window.set_hexpand(true);

    tab->header_box = Gtk::manage(new Gtk::Box(Gtk::Orientation::HORIZONTAL, 6));
    tab->title_label = Gtk::manage(new Gtk::Label(tab->filename));
    tab->title_label->set_tooltip_text(Glib::ustring::compose(_("Git-Diff für: %1"), filepath));
    auto close_btn = Gtk::manage(new Gtk::Button());
    close_btn->set_label("✕");
    close_btn->set_has_frame(false);
    close_btn->set_tooltip_text(_("Diff-Ansicht schließen (Strg+W)"));

    tab->header_box->append(*(tab->title_label));
    tab->header_box->append(*close_btn);

    close_btn->signal_clicked().connect([this, tab]() {
        request_close_tab(tab);
    });

    m_Tabs.push_back(tab);
    m_Notebook.append_page(tab->scrolled_window, *(tab->header_box));
    m_Notebook.set_current_page(m_Notebook.get_n_pages() - 1);

    notify_tabs_changed();
}

/**
 * @brief Speichert die aktuell im Fokus liegende Datei.
 */
void EditorView::save_current_file() {
    int page = m_Notebook.get_current_page();
    if (page < 0 || page >= static_cast<int>(m_Tabs.size())) return;
    if (m_Tabs[page]->is_diff) return;
    save_tab_file(m_Tabs[page]);
}

/**
 * @brief Speichert den aktiven Reiter unter neuem Pfad und benennt den Reiter um.
 * @param[in] new_filepath Zielpfad.
 */
void EditorView::save_as_current_file(const std::string& new_filepath) {
    auto tab = get_current_tab();
    if (!tab || tab->is_diff) return;
    tab->filepath = new_filepath;
    tab->filename = Glib::path_get_basename(new_filepath);
    if (tab->title_label) {
        tab->title_label->set_text(tab->filename);
        tab->title_label->set_tooltip_text(tab->filepath);
    }
    save_tab_file(tab);
    update_file_context(new_filepath);
    m_SignalActiveFileChanged.emit(new_filepath);
}

/**
 * @brief Schreibt den Pufferinhalt eines Tabs in dessen Quellcodedatei und stößt inkrementelles Re-Parsing an.
 * @param[in] tab Der zu speichernde Tab.
 */
void EditorView::save_tab_file(const std::shared_ptr<EditorTab>& tab) {
    if (!tab || tab->is_diff || !tab->text_buffer) return;
    std::string content = tab->text_buffer->get_text();
    try {
        std::ofstream outFile(tab->filepath);
        if (outFile.is_open()) {
            outFile << content;
            outFile.close();
            tab->is_modified = false;
            update_tab_title(tab);

            if (m_ClangNavigator && is_cpp_source_file(tab->filepath)) {
                m_ClangNavigator->update_file_async(tab->filepath, content);
            }
        }
    } catch (const std::exception& ex) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << Glib::ustring::compose(_("[!] Fehler beim Speichern: %1"), ex.what()) << std::endl;
    }
}

/**
 * @brief Beendet den aktuell fokussierten Reiter.
 */
void EditorView::close_current_tab() {
    int page = m_Notebook.get_current_page();
    if (page >= 0 && page < static_cast<int>(m_Tabs.size())) {
        request_close_tab(m_Tabs[page]);
    }
}

/**
 * @brief Aktualisiert die Überschrift des Tab-Reiters basierend auf Modifikationsstatus.
 * @param[in] tab Betroffener Tab.
 */
void EditorView::update_tab_title(const std::shared_ptr<EditorTab>& tab) {
    if (!tab || !tab->title_label) return;
    std::string title = tab->filename;
    if (tab->is_modified && !tab->is_diff) title += "*";
    tab->title_label->set_text(title);
    tab->title_label->set_tooltip_text(
        tab->filepath + (tab->is_modified ? std::string(" ") + _("(ungespeichert)") : ""));
}

/**
 * @brief Fordert zum Schließen eines Tabs auf und zeigt bei ungespeicherten Daten einen Auswahldialog.
 * @param[in] tab Zu schließender Tab.
 */
void EditorView::request_close_tab(const std::shared_ptr<EditorTab>& tab) {
    if (!tab) return;
    if (tab->is_diff) {
        close_tab_for_real(tab);
        return;
    }

    if (tab->is_modified) {
        auto dialog = Gtk::AlertDialog::create(_("Ungespeicherte Änderungen"));
        dialog->set_message(Glib::ustring::compose(_("Die Datei \"%1\" wurde verändert."), tab->filename));
        dialog->set_detail(_("Möchtest du die Änderungen vor dem Schließen speichern?"));
        dialog->set_buttons({_("Abbrechen"), _("Speichern"), _("Verwerfen")});
        dialog->set_cancel_button(0);
        dialog->set_default_button(1);

        Gtk::Window* parent = dynamic_cast<Gtk::Window*>(get_root());
        auto handle_response = [this, tab](int response) {
            if (response == 1) {
                save_tab_file(tab);
                close_tab_for_real(tab);
            } else if (response == 2) {
                close_tab_for_real(tab);
            }
        };

        if (parent) {
            dialog->choose(*parent, [this, dialog, handle_response](const Glib::RefPtr<Gio::AsyncResult>& result) {
                try {
                    int response = dialog->choose_finish(result);
                    handle_response(response);
                } catch (...) {}
            });
        } else {
            close_tab_for_real(tab);
        }
    } else {
        close_tab_for_real(tab);
    }
}

/**
 * @brief Schließt den Tab ohne weitere Prüfungen und entfernt ihn aus dem Notebook.
 * @param[in] tab Zu entfernender Tab.
 */
void EditorView::close_tab_for_real(const std::shared_ptr<EditorTab>& tab) {
    for (auto it = m_Tabs.begin(); it != m_Tabs.end(); ++it) {
        if (*it == tab) {
            int idx = std::distance(m_Tabs.begin(), it);
            m_Notebook.remove_page(idx);
            m_Tabs.erase(it);
            break;
        }
    }
    notify_tabs_changed();

    if (m_Tabs.empty()) {
        update_file_context("");
        m_SignalActiveFileChanged.emit("");
    } else {
        auto current = get_current_tab();
        if (current) {
            update_file_context(current->filepath);
            m_SignalActiveFileChanged.emit(current->filepath);
        }
    }
}

/**
 * @brief Zeigt die Suchen-/Ersetzen-Leiste an.
 * @param[in] replace_mode true für Ersetzen-Modus.
 */
void EditorView::show_search_bar(bool replace_mode) {
    m_ReplaceMode = replace_mode;
    m_ReplaceInputBox.set_visible(m_ReplaceMode);
    m_SearchBox.set_visible(true);
    m_SearchEntry.grab_focus();
    m_SearchEntry.select_region(0, -1);
}

/**
 * @brief Blendet die Suchen-Leiste aus.
 */
void EditorView::hide_search_bar() {
    m_SearchBox.set_visible(false);
    m_SearchStatusLabel.set_text("");
    auto tab = get_current_tab();
    if (tab && tab->source_view_widget) {
        tab->source_view_widget->grab_focus();
    }
}

/**
 * @brief Sucht nach dem nächsten Vorkommen des eingegebenen Begriffs.
 */
void EditorView::on_search_next() {
    auto tab = get_current_tab();
    if (!tab || !tab->text_buffer) return;
    std::string query = m_SearchEntry.get_text();
    if (query.empty()) return;

    auto buffer = tab->text_buffer;

    auto scroll_to_match = [tab]() {
        if (tab && tab->source_view_widget && tab->source_buffer) {
            gtk_text_view_scroll_mark_onscreen(
                GTK_TEXT_VIEW(tab->source_view_widget->gobj()),
                gtk_text_buffer_get_insert(GTK_TEXT_BUFFER(tab->source_buffer))
            );
        }
    };

    Gtk::TextIter search_start;
    Gtk::TextIter sel_start, sel_end;
    if (buffer->get_selection_bounds(sel_start, sel_end)) {
        search_start = sel_end;
    } else {
        search_start = buffer->get_insert()->get_iter();
    }

    Gtk::TextIter match_start, match_end;
    if (search_start.forward_search(query, Gtk::TextSearchFlags::CASE_INSENSITIVE, match_start, match_end)) {
        buffer->select_range(match_start, match_end);
        scroll_to_match();
        m_SearchStatusLabel.set_text(_("Gefunden"));
    } else {
        Gtk::TextIter start = buffer->begin();
        if (start.forward_search(query, Gtk::TextSearchFlags::CASE_INSENSITIVE, match_start, match_end)) {
            buffer->select_range(match_start, match_end);
            scroll_to_match();
            m_SearchStatusLabel.set_text(_("Am Anfang fortgesetzt"));
        } else {
            m_SearchStatusLabel.set_text(_("Nicht gefunden"));
        }
    }
}

/**
 * @brief Ersetzt den aktuell selektierten Treffer und springt zum nächsten.
 */
void EditorView::on_replace_current() {
    auto tab = get_current_tab();
    if (!tab || tab->is_diff || !tab->text_buffer || !tab->source_buffer) return;
    auto buffer = tab->text_buffer;

    Gtk::TextIter start, end;
    if (!buffer->get_selection_bounds(start, end)) {
        on_search_next();
        if (!buffer->get_selection_bounds(start, end)) {
            return;
        }
    }

    Glib::ustring replacement = m_ReplaceEntry.get_text();

    GtkTextIter c_start, c_end;
    gtk_text_buffer_get_selection_bounds(GTK_TEXT_BUFFER(tab->source_buffer), &c_start, &c_end);
    
    gtk_text_buffer_begin_user_action(GTK_TEXT_BUFFER(tab->source_buffer));
    gtk_text_buffer_delete(GTK_TEXT_BUFFER(tab->source_buffer), &c_start, &c_end);
    gtk_text_buffer_insert(GTK_TEXT_BUFFER(tab->source_buffer), &c_start, replacement.c_str(), replacement.bytes());
    gtk_text_buffer_end_user_action(GTK_TEXT_BUFFER(tab->source_buffer));

    on_search_next();
}

/**
 * @brief Ersetzt sämtliche Vorkommen des Suchbegriffs im aktiven Reiter ohne Endlosschleife.
 */
void EditorView::on_replace_all() {
    auto tab = get_current_tab();
    if (!tab || tab->is_diff || !tab->text_buffer || !tab->source_buffer) return;
    
    Glib::ustring query = m_SearchEntry.get_text();
    Glib::ustring replacement = m_ReplaceEntry.get_text();
    if (query.empty()) return;

    auto buffer = tab->text_buffer;
    GtkTextBuffer* c_buffer = GTK_TEXT_BUFFER(tab->source_buffer);
    int count = 0;

    gtk_text_buffer_begin_user_action(c_buffer);

    Gtk::TextIter iter = buffer->begin();
    Gtk::TextIter match_start, match_end;

    while (iter.forward_search(query, Gtk::TextSearchFlags::CASE_INSENSITIVE, match_start, match_end, buffer->end())) {
        int replace_offset = match_start.get_offset();

        GtkTextIter c_start = *match_start.gobj();
        GtkTextIter c_end = *match_end.gobj();

        gtk_text_buffer_delete(c_buffer, &c_start, &c_end);
        gtk_text_buffer_insert(c_buffer, &c_start, replacement.c_str(), replacement.bytes());
        count++;

        iter = buffer->get_iter_at_offset(replace_offset + replacement.length());

        if (iter.is_end()) {
            break;
        }
    }
    gtk_text_buffer_end_user_action(c_buffer);

    m_SearchStatusLabel.set_text(std::to_string(count) + " " + _("ersetzt"));
}

/**
 * @brief Sendet den Textinhalt des aktiven Reiters an das Drucksystem.
 */
void EditorView::print_document() {
    auto tab = get_current_tab();
    if (!tab || !tab->text_buffer) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << _("[!] Drucken fehlgeschlagen: Kein aktiver Tab oder Puffer gefunden.") << std::endl;
        return;
    }

    try {
        auto print_op = Gtk::PrintOperation::create();
        print_op->set_n_pages(1);

        print_op->signal_begin_print().connect([print_op, tab](const Glib::RefPtr<Gtk::PrintContext>& context) {
            auto layout = context->create_pango_layout();
            layout->set_text(tab->text_buffer->get_text());

            double width = context->get_width();
            double height = context->get_height();

            if (width > 0) {
                layout->set_width(static_cast<int>(width * Pango::SCALE));
                layout->set_wrap(Pango::WrapMode::WORD_CHAR);
            }

            Pango::Rectangle ink_rect, logical_rect;
            layout->get_extents(ink_rect, logical_rect);
            double text_height = static_cast<double>(logical_rect.get_height()) / Pango::SCALE;

            if (height > 0 && text_height > 0) {
                int num_pages = std::max(1, static_cast<int>(std::ceil(text_height / height)));
                print_op->set_n_pages(num_pages);
            } else {
                print_op->set_n_pages(1);
            }
        });

        print_op->signal_draw_page().connect([tab](const Glib::RefPtr<Gtk::PrintContext>& context, int page_nr) {
            auto cr = context->get_cairo_context();
            if (!cr) return;

            cr->set_source_rgb(1.0, 1.0, 1.0);
            cr->paint();
            cr->set_source_rgb(0, 0, 0);

            try {
                Pango::FontDescription font("Monospace 10");
                auto layout = context->create_pango_layout();
                layout->set_font_description(font);
                layout->set_text(tab->text_buffer->get_text());

                double width = context->get_width();
                double height = context->get_height();

                if (width > 0) {
                    layout->set_width(static_cast<int>(width * Pango::SCALE));
                    layout->set_wrap(Pango::WrapMode::WORD_CHAR);
                }

                if (height > 0 && page_nr > 0) {
                    cr->translate(0.0, -page_nr * height);
                }

                cr->move_to(36.0, 36.0);
                layout->show_in_cairo_context(cr);
            } catch (const std::exception& ex) {
                // ToDo: Noch auf neues Log System umstellen
                std::cerr << Glib::ustring::compose(_("[!] Fehler beim Rendern von Seite %1: %2"), page_nr, ex.what()) << std::endl;
            }
        });

        Gtk::Window* parent = dynamic_cast<Gtk::Window*>(get_root());
        Gtk::PrintOperation::Result result;

        if (parent) {
            result = print_op->run(Gtk::PrintOperation::Action::PRINT_DIALOG, *parent);
        } else {
            result = print_op->run(Gtk::PrintOperation::Action::PRINT_DIALOG);
        }

        if (result == Gtk::PrintOperation::Result::APPLY) {
            // ToDo: Noch auf neues Log System umstellen
            std::cout << _("[*] Druckvorgang erfolgreich an CUPS übergeben.") << std::endl;
        } else if (result == Gtk::PrintOperation::Result::ERROR) {
            // ToDo: Noch auf neues Log System umstellen
            std::cerr << _("[!] Druckoperation mit Fehler abgebrochen.") << std::endl;
        }
    } catch (const std::exception& ex) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << Glib::ustring::compose(_("[!] Ausnahme im Druck-Workflow: %1"), ex.what()) << std::endl;
    }
}

/**
 * @brief Rendert das aktive Dokument als PDF und startet einen Betrachter.
 */
void EditorView::preview_document() {
    auto tab = get_current_tab();
    if (!tab || !tab->text_buffer) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << _("[!] Vorschau fehlgeschlagen: Kein aktiver Tab oder Puffer gefunden.") << std::endl;
        return;
    }

    std::string preview_path = "/tmp/ai_workstation_preview.pdf";

    try {
        auto print_op = Gtk::PrintOperation::create();
        print_op->set_export_filename(preview_path);
        print_op->set_n_pages(1);

        print_op->signal_begin_print().connect([print_op, tab](const Glib::RefPtr<Gtk::PrintContext>& context) {
            auto layout = context->create_pango_layout();
            layout->set_text(tab->text_buffer->get_text());

            double width = context->get_width();
            double height = context->get_height();

            if (width > 0) {
                layout->set_width(static_cast<int>(width * Pango::SCALE));
                layout->set_wrap(Pango::WrapMode::WORD_CHAR);
            }

            Pango::Rectangle ink_rect, logical_rect;
            layout->get_extents(ink_rect, logical_rect);
            double text_height = static_cast<double>(logical_rect.get_height()) / Pango::SCALE;

            if (height > 0 && text_height > 0) {
                int num_pages = std::max(1, static_cast<int>(std::ceil(text_height / height)));
                print_op->set_n_pages(num_pages);
            } else {
                print_op->set_n_pages(1);
            }
        });

        print_op->signal_draw_page().connect([tab](const Glib::RefPtr<Gtk::PrintContext>& context, int page_nr) {
            auto cr = context->get_cairo_context();
            if (!cr) return;

            cr->set_source_rgb(1.0, 1.0, 1.0);
            cr->paint();
            cr->set_source_rgb(0, 0, 0);

            try {
                Pango::FontDescription font("Monospace 10");
                auto layout = context->create_pango_layout();
                layout->set_font_description(font);
                layout->set_text(tab->text_buffer->get_text());

                double width = context->get_width();
                double height = context->get_height();

                if (width > 0) {
                    layout->set_width(static_cast<int>(width * Pango::SCALE));
                    layout->set_wrap(Pango::WrapMode::WORD_CHAR);
                }

                if (height > 0 && page_nr > 0) {
                    cr->translate(0.0, -page_nr * height);
                }

                cr->move_to(36.0, 36.0);
                layout->show_in_cairo_context(cr);
            } catch (const std::exception& ex) {
                // ToDo: Noch auf neues Log System umstellen
                std::cerr << Glib::ustring::compose(_("[!] Fehler beim Rendern der Vorschau-Seite %1: %2"), page_nr, ex.what()) << std::endl;
            }
        });

        auto result = print_op->run(Gtk::PrintOperation::Action::EXPORT);
        if (result == Gtk::PrintOperation::Result::APPLY) {
            std::string cmd = "xdg-open \"" + preview_path + "\" &";
            (void)std::system(cmd.c_str());
            // ToDo: Noch auf neues Log System umstellen
            std::cout << _("[*] Vorschau erfolgreich generiert und geöffnet.") << std::endl;
        }
    } catch (const std::exception& ex) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << Glib::ustring::compose(_("[!] Ausnahme in der Vorschau: %1"), ex.what()) << std::endl;
    }
}

/**
 * @brief Schließt alle Tabs mit Bestätigungsabfrage bei ungespeicherten Daten.
 * @param[in] callback Callback mit Schließentscheidung.
 */
void EditorView::close_all_tabs_with_prompt(std::function<void(bool)> callback) {
    bool has_unsaved = false;
    for (const auto& tab : m_Tabs) {
        if (!tab->is_diff && tab->is_modified) { has_unsaved = true; break; }
    }
    if (has_unsaved) {
        auto dialog = Gtk::AlertDialog::create(_("Ungespeicherte Änderungen"));
        dialog->set_message(_("Es gibt ungespeicherte Änderungen in offenen Tabs."));
        dialog->set_detail(_("Möchtest du fortfahren?"));
        dialog->set_buttons({_("Abbrechen"), _("Fortfahren")});
        
        Gtk::Window* parent = dynamic_cast<Gtk::Window*>(get_root());
        if (parent) {
            dialog->choose(*parent, [this, dialog, callback](const Glib::RefPtr<Gio::AsyncResult>& result) {
                try {
                    int response = dialog->choose_finish(result);
                    if (response == 1) {
                        m_Tabs.clear();
                        while (m_Notebook.get_n_pages() > 0) m_Notebook.remove_page(0);
                        m_RefResultsView.clear_results();
                        notify_tabs_changed();
                        update_file_context("");
                        m_SignalActiveFileChanged.emit("");
                        callback(true);
                    } else {
                        callback(false);
                    }
                } catch (...) { callback(false); }
            });
            return;
        }
    }
    m_Tabs.clear();
    while (m_Notebook.get_n_pages() > 0) m_Notebook.remove_page(0);
    m_RefResultsView.clear_results();
    notify_tabs_changed();
    update_file_context("");
    m_SignalActiveFileChanged.emit("");
    callback(true);
}

/**
 * @brief Behandelt den Fenster-Schließvorgang und prüft alle Tabs.
 * @param[in] callback Callback für den Schließprozess.
 */
void EditorView::handle_window_close(std::function<void(bool)> callback) {
    close_all_tabs_with_prompt(callback);
}

/**
 * @brief Ermittelt, ob ungespeicherte Tabs vorhanden sind.
 * @return true, falls modifizierte Dokumente existieren.
 */
bool EditorView::has_unsaved_tabs() const {
    for (const auto& tab : m_Tabs) {
        if (!tab->is_diff && tab->is_modified) return true;
    }
    return false;
}

/**
 * @brief Setzt das Projektverzeichnis für den semantischen ClangNavigator und bindet Ereignisse an.
 * @param[in] root Projektwurzelverzeichnis.
 */
void EditorView::set_project_root(const std::filesystem::path& root) {
    if (!m_ClangNavigator) {
        m_ClangNavigator = std::make_unique<ClangNavigator>(root);
    } else {
        m_ClangNavigator->set_project_root(root);
    }

    m_RefResultsView.clear_results();

    if (m_ClangNavigator) {
        m_ClangNavigator->signal_indexing_finished().connect([](size_t symbols, size_t refs) {
            core::LogManager::getInstance().logInfo(
                Glib::ustring::compose(
                    _("Symbol-Indexierung abgeschlossen: %1 Symbole, %2 Referenzen erfasst."),
                    symbols, refs
                )
            );
        });
    }
}

/**
 * @brief Richtet Aktionen für Quelltextnavigation (Go to Declaration/Implementation/References) ein.
 */
void EditorView::setup_editor_actions() {
    auto action_group = Gio::SimpleActionGroup::create();

    auto execute_navigation = [this](bool implementation) {
        if (!m_ClangNavigator) return;
        auto tab = get_current_tab();
        if (!tab || tab->is_diff || !tab->text_buffer) return;
        auto buffer = tab->text_buffer;
        auto insert_iter = buffer->get_insert()->get_iter();
        int line = insert_iter.get_line() + 1;
        int column = insert_iter.get_line_offset() + 1;
        std::string current_file = tab->filepath;
        std::string file_content = buffer->get_text();

        NavigationResult res;
        if (implementation) {
            res = m_ClangNavigator->find_implementation(current_file, line, column, file_content);
        } else {
            res = m_ClangNavigator->find_declaration(current_file, line, column, file_content);
        }

        if (res.success) {
            open_file(res.file_path);

            auto target_tab = get_current_tab();
            if (target_tab && target_tab->text_buffer && target_tab->source_view_widget) {
                int target_line = res.line;
                int target_column = res.column;

                Glib::signal_idle().connect([target_tab, target_line, target_column]() {
                    if (!target_tab || !target_tab->text_buffer || !target_tab->source_view_widget) {
                        return false;
                    }

                    Gtk::TextIter start_iter = target_tab->text_buffer->get_iter_at_line_offset(target_line - 1, target_column - 1);
                    Gtk::TextIter end_iter = start_iter;
                    end_iter.forward_word_end();
                    target_tab->text_buffer->select_range(start_iter, end_iter);

                    GtkTextView* gtk_tv = GTK_TEXT_VIEW(target_tab->source_view_widget->gobj());
                    gtk_text_view_scroll_to_iter(
                        gtk_tv,
                        start_iter.gobj(),
                        0.0,
                        TRUE,
                        0.0,
                        0.5
                    );

                    target_tab->source_view_widget->grab_focus();
                    return false;
                });
            }
        }
    };

    m_action_goto_declaration = Gio::SimpleAction::create("go-to-declaration");
    m_action_goto_declaration->signal_activate().connect([execute_navigation](const Glib::VariantBase&) {
        execute_navigation(false);
    });

    m_action_goto_implementation = Gio::SimpleAction::create("go-to-implementation");
    m_action_goto_implementation->signal_activate().connect([execute_navigation](const Glib::VariantBase&) {
        execute_navigation(true);
    });

    m_action_find_references = Gio::SimpleAction::create("find-references");
    m_action_find_references->signal_activate().connect([this](const Glib::VariantBase&) {
        find_references_at_cursor();
    });

    action_group->add_action(m_action_goto_declaration);
    action_group->add_action(m_action_goto_implementation);
    action_group->add_action(m_action_find_references);
    insert_action_group("editor", action_group);
}

/**
 * @brief Aktiviert oder deaktiviert C++ Navigationsaktionen basierend auf der Dateiendung.
 * @param[in] file_path Pfad der Datei.
 */
void EditorView::update_file_context(const std::string& file_path) {
    bool is_cpp = is_cpp_source_file(file_path);

    if (m_action_goto_declaration) {
        m_action_goto_declaration->set_enabled(is_cpp);
    }
    if (m_action_goto_implementation) {
        m_action_goto_implementation->set_enabled(is_cpp);
    }
    if (m_action_find_references) {
        m_action_find_references->set_enabled(is_cpp);
    }
}

/**
 * @brief Liefert das Signal, das bei einem Wechsel der aktuell geöffneten bzw. fokussierten Datei emittiert wird.
 * @return Signal, welches den neuen Dateipfad (oder einen leeren String) als Argument übergibt.
 */
sigc::signal<void(const std::string&)> EditorView::signal_active_file_changed() {
    return m_SignalActiveFileChanged;
}

/**
 * @brief Liefert alle aktuell geöffneten Tabs als Paare von (Dateipfad, Pufferinhalt).
 * @return Vektor von Paaren (filepath, content).
 */
std::vector<std::pair<std::string, std::string>> EditorView::get_open_buffers() const {
    std::vector<std::pair<std::string, std::string>> buffers;
    buffers.reserve(m_Tabs.size());
    for (const auto& tab : m_Tabs) {
        if (tab && !tab->is_diff && tab->text_buffer) {
            buffers.emplace_back(tab->filepath, tab->text_buffer->get_text());
        }
    }
    return buffers;
}

/**
 * @brief Führt an der aktuellen Cursorposition eine projektweite Referenzsuche durch (< 10 ms).
 * Zeigt die gefundenen Referenzen unmittelbar im interaktiven Ergebnis-Panel an.
 * @return ReferenceSearchResult mit allen gefundenen Referenzen.
 */
ReferenceSearchResult EditorView::find_references_at_cursor() {
    if (!m_ClangNavigator) return {};
    auto tab = get_current_tab();
    if (!tab || tab->is_diff || !tab->text_buffer) return {};

    auto buffer = tab->text_buffer;
    auto insert_iter = buffer->get_insert()->get_iter();
    int line = insert_iter.get_line() + 1;
    int column = insert_iter.get_line_offset() + 1;
    std::string current_file = tab->filepath;
    std::string file_content = buffer->get_text();

    auto open_buffers = get_open_buffers();
    auto result = m_ClangNavigator->find_all_references(current_file, line, column, file_content, open_buffers);
    show_reference_results(result);
    return result;
}

/**
 * @brief Zeigt die Liste der gefundenen Referenzen im unteren Panel an.
 * @param[in] result Die darzustellenden Referenzergebnisse.
 */
void EditorView::show_reference_results(const ReferenceSearchResult& result) {
    m_RefResultsView.set_results(result);
    int current_height = get_height();
    if (current_height > 250) {
        m_EditorSplitPaned.set_position(static_cast<int>(current_height * 0.65));
    }
}

/**
 * @brief Blendet das Referenzsuchergebnis-Panel aus und leert die Trefferliste.
 */
void EditorView::hide_reference_results() {
    m_RefResultsView.clear_results();
}
