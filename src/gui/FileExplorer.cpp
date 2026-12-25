/**
 * @file FileExplorer.cpp
 * @brief Implementierung der Klasse FileExplorer für die Navigation im Dateisystem mit Git-Statusindikatoren.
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

#include "gui/FileExplorer.hpp"
#include "core/I18n.h"
#include "ConfigManager.hpp"
#include <giomm/file.h>
#include <glibmm/datetime.h>
#include <glibmm/keyfile.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <cctype>

// Statischer Cache zur Vermeidung von redundanten Schreibvorgängen
static int s_LastWidthName = -1;
static int s_LastWidthGit = -1;
static int s_LastWidthTime = -1;
static int s_LastWidthSize = -1;
static std::vector<int> s_LastOrder;

/**
 * @brief Konstruktor der FileExplorer-Klasse.
 * Initialisiert Spaltenrenderer, Ereignis-Controller für Tastatur, Git-Statusanzeige und Kontextmenüs.
 */
FileExplorer::FileExplorer() {
    m_IsLoadingColumns = true;

    m_TreeModel = Gtk::TreeStore::create(m_Columns);
    m_TreeView.set_model(m_TreeModel);
    m_TreeView.set_tooltip_text(_("Projektbaum: Doppelklick zum Öffnen, Klick in Spalte 'Git' für Diff, Rechtsklick für Kontextmenü"));

    // Multi-Select Modus aktivieren
    m_TreeView.get_selection()->set_mode(Gtk::SelectionMode::MULTIPLE);

    // Spalte 0: Name (mit visueller Farbcodierung nach Git-Status)
    auto renderer_name = Gtk::manage(new Gtk::CellRendererText());
    int col_name_idx = m_TreeView.append_column(_("Projektstruktur"), *renderer_name);
    m_ColName = m_TreeView.get_column(col_name_idx - 1);
    if (m_ColName) {
        m_ColName->set_sizing(Gtk::TreeViewColumn::Sizing::FIXED);
        m_ColName->set_reorderable(true);
        m_ColName->set_resizable(true);
        m_ColName->set_min_width(50);
        m_ColName->set_fixed_width(200);
        m_ColName->pack_start(*renderer_name, true);
        m_ColName->set_cell_data_func(*renderer_name, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto row = *iter;
            Glib::ustring name = row[m_Columns.m_col_name];
            bool touched = row[m_Columns.m_col_touched];
            bool is_parent = row[m_Columns.m_col_is_parent_link];
            bool is_file = row[m_Columns.m_col_is_file];
            Glib::ustring git_status = row[m_Columns.m_col_git_status];
            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (!text_renderer) return;

            text_renderer->property_text() = name;
            if (is_parent) {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#4A90E2";
            } else if (touched) {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#D9534F";
            } else if (!is_file && git_status == "•") {
                // Folder, der veränderte Artifakte enthält (auch rekursiv) -> Gelb kennzeichnen
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#E5A50A";
            } else if (is_file && (git_status == "M" || git_status == "R")) {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#E5A50A"; // Gelb/Orange für modifiziert
            } else if (is_file && git_status == "A") {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#2ECC71"; // Grün für gestaged/hinzugefügt
            } else if (is_file && (git_status == "?" || git_status == "??")) {
                text_renderer->property_weight() = PANGO_WEIGHT_NORMAL;
                text_renderer->property_foreground() = "#1ABC9C"; // Cyan/Türkis für ungetrackt
            } else if (is_file && git_status == "D") {
                text_renderer->property_weight() = PANGO_WEIGHT_NORMAL;
                text_renderer->property_foreground() = "#E74C3C"; // Rot für gelöscht
            } else if (is_file && (git_status == "U" || git_status == "!")) {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#E74C3C"; // Rot für Konflikte
            } else {
                // Unmodifiziertes Artifakt: Schriftgewicht und Farbe zuverlässig auf Standard zurücksetzen
                text_renderer->property_weight() = PANGO_WEIGHT_NORMAL;
                text_renderer->property_foreground_set() = false;
            }
        });

        m_ColName->property_width().signal_changed().connect([this]() {
            if (!m_IsLoadingColumns) {
                int w = m_ColName->get_width();
                if (w > 10) m_ColName->set_fixed_width(w);
                save_column_order_to_ini();
            }
        });
    }

    // Spalte 1: Git-Status-Kürzel
    auto renderer_git = Gtk::manage(new Gtk::CellRendererText());
    renderer_git->property_alignment() = Pango::Alignment::CENTER;
    int col_git_idx = m_TreeView.append_column(_("Git"), *renderer_git);
    m_ColGit = m_TreeView.get_column(col_git_idx - 1);
    if (m_ColGit) {
        m_ColGit->set_sizing(Gtk::TreeViewColumn::Sizing::FIXED);
        m_ColGit->set_reorderable(true);
        m_ColGit->set_resizable(true);
        m_ColGit->set_min_width(45);
        m_ColGit->set_fixed_width(55);
        m_ColGit->pack_start(*renderer_git, false);
        m_ColGit->set_cell_data_func(*renderer_git, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto row = *iter;
            Glib::ustring status = row[m_Columns.m_col_git_status];
            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (!text_renderer) return;

            text_renderer->property_text() = status;
            if (status == "M" || status == "R" || status == "•") {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#E5A50A";
            } else if (status == "A") {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#2ECC71";
            } else if (status == "?" || status == "??") {
                text_renderer->property_weight() = PANGO_WEIGHT_NORMAL;
                text_renderer->property_foreground() = "#1ABC9C";
            } else if (status == "D" || status == "U" || status == "!") {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#E74C3C";
            } else {
                text_renderer->property_weight() = PANGO_WEIGHT_NORMAL;
                text_renderer->property_foreground_set() = false;
            }
        });

        m_ColGit->property_width().signal_changed().connect([this]() {
            if (!m_IsLoadingColumns) {
                int w = m_ColGit->get_width();
                if (w > 10) m_ColGit->set_fixed_width(w);
                save_column_order_to_ini();
            }
        });
    }

    // Spalte 2: Geändert am
    auto renderer_time = Gtk::manage(new Gtk::CellRendererText());
    int col_time_idx = m_TreeView.append_column(_("Geändert am"), *renderer_time);
    m_ColTime = m_TreeView.get_column(col_time_idx - 1);
    if (m_ColTime) {
        m_ColTime->set_sizing(Gtk::TreeViewColumn::Sizing::FIXED);
        m_ColTime->set_reorderable(true);
        m_ColTime->set_resizable(true);
        m_ColTime->set_min_width(50);
        m_ColTime->set_fixed_width(120);
        m_ColTime->pack_start(*renderer_time, false);
        m_ColTime->set_cell_data_func(*renderer_time, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto row = *iter;
            Glib::ustring time_str = row[m_Columns.m_col_timestamp];
            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (!text_renderer) return;

            text_renderer->property_text() = time_str;
            if (!time_str.empty()) {
                text_renderer->property_foreground() = "#8e8e8e";
            } else {
                text_renderer->property_foreground_set() = false;
            }
        });

        m_ColTime->property_width().signal_changed().connect([this]() {
            if (!m_IsLoadingColumns) {
                int w = m_ColTime->get_width();
                if (w > 10) m_ColTime->set_fixed_width(w);
                save_column_order_to_ini();
            }
        });
    }

    // Spalte 3: Dateigröße
    auto renderer_size = Gtk::manage(new Gtk::CellRendererText());
    int col_size_idx = m_TreeView.append_column(_("Größe"), *renderer_size);
    m_ColSize = m_TreeView.get_column(col_size_idx - 1);
    if (m_ColSize) {
        m_ColSize->set_sizing(Gtk::TreeViewColumn::Sizing::FIXED);
        m_ColSize->set_reorderable(true);
        m_ColSize->set_resizable(true);
        m_ColSize->set_min_width(40);
        m_ColSize->set_fixed_width(80);
        m_ColSize->pack_start(*renderer_size, false);
        m_ColSize->set_cell_data_func(*renderer_size, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto row = *iter;
            Glib::ustring size_str = row[m_Columns.m_col_size];
            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (!text_renderer) return;

            text_renderer->property_text() = size_str;
            if (!size_str.empty()) {
                text_renderer->property_foreground() = "#8e8e8e";
            } else {
                text_renderer->property_foreground_set() = false;
            }
        });

        m_ColSize->property_width().signal_changed().connect([this]() {
            if (!m_IsLoadingColumns) {
                int w = m_ColSize->get_width();
                if (w > 10) m_ColSize->set_fixed_width(w);
                save_column_order_to_ini();
            }
        });
    }

    // Spaltenreihenfolge bei Verschieben automatisch in projekt.ini persistieren
    m_TreeView.signal_columns_changed().connect([this]() {
        if (!m_IsLoadingColumns) {
            save_column_order_to_ini();
        }
    });

    m_TreeView.signal_row_activated().connect(
        sigc::mem_fun(*this, &FileExplorer::on_row_activated)
    );
    set_child(m_TreeView);
    set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);

    refresh_tree();
    setup_recursive_monitor(m_RootPath);
    setup_drag_and_drop();

    // Rechtsklick-Gesture für das Kontextmenü
    auto right_click_gesture = Gtk::GestureClick::create();
    right_click_gesture->set_button(3);
    right_click_gesture->signal_pressed().connect([this](int n_press, double x, double y) {
        on_right_click_gesture(n_press, x, y);
    });
    m_TreeView.add_controller(right_click_gesture);

    // Tastatur-Shortcuts für Datei-Operationen
    auto key_controller = Gtk::EventControllerKey::create();
    key_controller->signal_key_pressed().connect([this](guint keyval, guint, Gdk::ModifierType state) {
        bool ctrl = (static_cast<unsigned int>(state & Gdk::ModifierType::CONTROL_MASK) != 0);
        if (ctrl) {
            if (keyval == GDK_KEY_c || keyval == GDK_KEY_C) {
                execute_copy();
                return true;
            } else if (keyval == GDK_KEY_x || keyval == GDK_KEY_X) {
                execute_cut();
                return true;
            } else if (keyval == GDK_KEY_v || keyval == GDK_KEY_V) {
                execute_paste();
                return true;
            } else if (keyval == GDK_KEY_o || keyval == GDK_KEY_O) {
                if (m_ActionGroup) m_ActionGroup->activate_action("open");
                return true;
            } else if (keyval == GDK_KEY_s || keyval == GDK_KEY_S) {
                if (m_ActionGroup) m_ActionGroup->activate_action("save-as");
                return true;
            } else if (keyval == GDK_KEY_r || keyval == GDK_KEY_R) {
                if (m_ActionGroup) m_ActionGroup->activate_action("rename");
                return true;
            } else if (keyval == GDK_KEY_n || keyval == GDK_KEY_N) {
                if (m_ActionGroup) m_ActionGroup->activate_action("new-file");
                return true;
            }
        } else {
            if (keyval == GDK_KEY_Delete || keyval == GDK_KEY_KP_Delete) {
                if (m_ActionGroup) m_ActionGroup->activate_action("delete");
                return true;
            }
        }
        return false;
    }, false);
    m_TreeView.add_controller(key_controller);

    m_PopoverMenu = Gtk::manage(new Gtk::PopoverMenu());
    m_PopoverMenu->set_parent(m_TreeView);

    setup_context_menu();
    load_column_order_from_ini();
    m_IsLoadingColumns = false;

    // Nach dem initialen GTK-Rendering nochmals Breiten sicherstellen
    Glib::signal_idle().connect_once([this]() {
        load_column_order_from_ini();
    });
}

/**
 * @brief Destruktor der FileExplorer-Klasse.
 * Hebt aktive Dateiüberwachungen auf.
 */
FileExplorer::~FileExplorer() {
    for (auto& monitor : m_DirectoryMonitors) {
        if (monitor) monitor->cancel();
    }
}

/**
 * @brief Aktualisiert den Git-Statuscache des Repositories und ermittelt modifizierte Ordner rekursiv.
 */
void FileExplorer::refresh_git_status() {
    m_GitFileStatusMap.clear();
    m_GitModifiedDirs.clear();

    if (m_RootPath.empty() || !m_GitController.isGitRepo()) {
        return;
    }

    core::GitStatus status = m_GitController.getStatus();
    for (const auto& file : status.files) {
        std::filesystem::path full = std::filesystem::path(m_RootPath) / file.path;
        std::string full_str;
        try {
            full_str = full.lexically_normal().string();
        } catch (...) {
            full_str = full.string();
        }

        m_GitFileStatusMap[full_str] = file.status;

        // Alle Elternordner rekursiv bis m_RootPath als verändert markieren
        try {
            std::filesystem::path root_norm = std::filesystem::path(m_RootPath).lexically_normal();
            std::filesystem::path parent = full.parent_path().lexically_normal();
            while (!parent.empty() && parent != root_norm) {
                auto rel = std::filesystem::relative(parent, root_norm);
                if (rel.empty() || rel.string().rfind("..", 0) == 0) {
                    break;
                }
                m_GitModifiedDirs.insert(parent.string());
                parent = parent.parent_path().lexically_normal();
            }
        } catch (...) {}
    }
}

/**
 * @brief Ermittelt den vollständigen Pfad zur anzuwendenden projekt.ini Datei.
 */
std::string FileExplorer::get_ini_path() const {
    if (!m_RootPath.empty()) {
        std::filesystem::path p = std::filesystem::path(m_RootPath) / "projekt.ini";
        if (std::filesystem::exists(p)) {
            return p.string();
        }
    }
    if (std::filesystem::exists("projekt.ini")) {
        return "projekt.ini";
    }
    return ConfigManager::getConfigFile().string();
}

/**
 * @brief Speichert Spaltenreihenfolge und Spaltenbreiten sofort in der projekt.ini.
 */
void FileExplorer::save_column_order_to_ini() {
    if (m_IsLoadingColumns) return;

    std::string ini_path = get_ini_path();
    
    auto cols = m_TreeView.get_columns();
    std::vector<int> order;
    for (auto* col : cols) {
        if (col == m_ColName) order.push_back(0);
        else if (col == m_ColGit) order.push_back(1);
        else if (col == m_ColTime) order.push_back(2);
        else if (col == m_ColSize) order.push_back(3);
    }

    if (order.empty()) return;

    int w0 = m_ColName ? (m_ColName->get_width() > 10 ? m_ColName->get_width() : m_ColName->get_fixed_width()) : 200;
    int w1 = m_ColGit ? (m_ColGit->get_width() > 10 ? m_ColGit->get_width() : m_ColGit->get_fixed_width()) : 55;
    int w2 = m_ColTime ? (m_ColTime->get_width() > 10 ? m_ColTime->get_width() : m_ColTime->get_fixed_width()) : 120;
    int w3 = m_ColSize ? (m_ColSize->get_width() > 10 ? m_ColSize->get_width() : m_ColSize->get_fixed_width()) : 80;

    if (w0 <= 10 && w1 <= 10 && w2 <= 10 && w3 <= 10) return;

    if (order == s_LastOrder && w0 == s_LastWidthName && w1 == s_LastWidthGit && w2 == s_LastWidthTime && w3 == s_LastWidthSize) {
        return;
    }

    std::vector<int> widths = {w0, w1, w2, w3};

    try {
        auto keyfile = Glib::KeyFile::create();
        if (std::filesystem::exists(ini_path)) {
            keyfile->load_from_file(ini_path, Glib::KeyFile::Flags::KEEP_COMMENTS | Glib::KeyFile::Flags::KEEP_TRANSLATIONS);
        }
        keyfile->set_integer_list("FileExplorer", "column_order", order);
        keyfile->set_integer_list("FileExplorer", "column_widths", widths);
        keyfile->save_to_file(ini_path);

        s_LastOrder = order;
        s_LastWidthName = w0;
        s_LastWidthGit = w1;
        s_LastWidthTime = w2;
        s_LastWidthSize = w3;
    } catch (const Glib::Error& e) {
        std::cerr << "[!] GLib-Fehler beim Speichern der Spalteneinstellungen in " << ini_path << ": " << e.what() << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "[!] Fehler beim Speichern der Spalteneinstellungen in " << ini_path << ": " << e.what() << std::endl;
    }
}

/**
 * @brief Lädt die Spaltenreihenfolge und Spaltenbreiten aus der projekt.ini und wendet sie an.
 */
void FileExplorer::load_column_order_from_ini() {
    std::string ini_path = get_ini_path();
    if (!std::filesystem::exists(ini_path)) return;

    try {
        auto keyfile = Glib::KeyFile::create();
        keyfile->load_from_file(ini_path);
        if (!keyfile->has_group("FileExplorer")) {
            return;
        }

        m_IsLoadingColumns = true;

        if (keyfile->has_key("FileExplorer", "column_widths")) {
            std::vector<int> widths = keyfile->get_integer_list("FileExplorer", "column_widths");
            // Schema: Index 0 = Name, Index 1 = Git, Index 2 = Time, Index 3 = Size
            if (widths.size() >= 4) {
                if (m_ColName && widths[0] > 10) m_ColName->set_fixed_width(widths[0]);
                if (m_ColGit && widths[1] > 10) m_ColGit->set_fixed_width(widths[1]);
                if (m_ColTime && widths[2] > 10) m_ColTime->set_fixed_width(widths[2]);
                if (m_ColSize && widths[3] > 10) m_ColSize->set_fixed_width(widths[3]);
            } else if (widths.size() >= 3) {
                if (m_ColName && widths[0] > 10) m_ColName->set_fixed_width(widths[0]);
                if (m_ColTime && widths[1] > 10) m_ColTime->set_fixed_width(widths[1]);
                if (m_ColSize && widths[2] > 10) m_ColSize->set_fixed_width(widths[2]);
            }
        }

        if (keyfile->has_key("FileExplorer", "column_order")) {
            std::vector<int> order = keyfile->get_integer_list("FileExplorer", "column_order");
            Gtk::TreeViewColumn* prev_col = nullptr;
            for (int id : order) {
                Gtk::TreeViewColumn* target_col = nullptr;
                if (id == 0) target_col = m_ColName;
                else if (id == 1) target_col = m_ColGit;
                else if (id == 2) target_col = m_ColTime;
                else if (id == 3) target_col = m_ColSize;

                if (target_col) {
                    if (!prev_col) {
                        m_TreeView.move_column_to_start(*target_col);
                    } else {
                        m_TreeView.move_column_after(*target_col, *prev_col);
                    }
                    prev_col = target_col;
                }
            }
        }

        auto cols = m_TreeView.get_columns();
        s_LastOrder.clear();
        for (auto* col : cols) {
            if (col == m_ColName) s_LastOrder.push_back(0);
            else if (col == m_ColGit) s_LastOrder.push_back(1);
            else if (col == m_ColTime) s_LastOrder.push_back(2);
            else if (col == m_ColSize) s_LastOrder.push_back(3);
        }
        s_LastWidthName = m_ColName ? m_ColName->get_fixed_width() : 200;
        s_LastWidthGit = m_ColGit ? m_ColGit->get_fixed_width() : 55;
        s_LastWidthTime = m_ColTime ? m_ColTime->get_fixed_width() : 120;
        s_LastWidthSize = m_ColSize ? m_ColSize->get_fixed_width() : 80;

        m_IsLoadingColumns = false;
    } catch (const Glib::Error& e) {
        m_IsLoadingColumns = false;
        std::cerr << "[!] GLib-Fehler beim Laden der Spalteneinstellungen aus " << ini_path << ": " << e.what() << std::endl;
    } catch (const std::exception& e) {
        m_IsLoadingColumns = false;
        std::cerr << "[!] Fehler beim Laden der Spalteneinstellungen aus " << ini_path << ": " << e.what() << std::endl;
    }
}

/**
 * @brief Legt das Basisverzeichnis fest und aktualisiert den Baum sowie den Git-Status.
 * @param path Zu setzender Wurzelpfad.
 */
void FileExplorer::set_root_path(const std::string& path) {
    try {
        m_RootPath = std::filesystem::absolute(path).lexically_normal().string();
    } catch (...) {
        m_RootPath = path;
    }

    m_GitController.setRepoPath(m_RootPath);

    for (auto& monitor : m_DirectoryMonitors) {
        if (monitor) monitor->cancel();
    }
    m_DirectoryMonitors.clear();

    std::vector<Gtk::TreeModel::Path> expanded_paths;
    save_expanded_state(Gtk::TreeModel::Path(), expanded_paths);
    m_TreeModel->clear();
    refresh_git_status();
    populate_tree(m_RootPath, Gtk::TreeModel::iterator());
    restore_expanded_state(expanded_paths);
    setup_recursive_monitor(m_RootPath);

    m_IsLoadingColumns = true;
    load_column_order_from_ini();
    m_IsLoadingColumns = false;
}

/**
 * @brief Registriert einen Callback beim Dateiklick.
 * @param callback Auszuführende Funktion.
 */
void FileExplorer::set_on_file_selected(std::function<void(const std::string&)> callback) {
    m_OnFileSelected = callback;
}

/**
 * @brief Registriert die Callback-Funktion zur Anforderung einer Git-Diff-Anzeige für eine Datei.
 * @param callback Zu rufende Funktion mit dem Pfad der Datei.
 */
void FileExplorer::set_on_diff_requested(std::function<void(const std::string&)> callback) {
    m_OnDiffRequested = std::move(callback);
}

/**
 * @brief Leitet das Öffnen einer Datei an den Callback weiter.
 * @param filepath Pfad der Datei.
 */
void FileExplorer::execute_open(const std::string& filepath) {
    if (m_OnFileSelected) {
        m_OnFileSelected(filepath);
    }
}

/**
 * @brief Kopiert die ausgewählten Dateien in die Zwischenablage.
 */
void FileExplorer::execute_copy() {
    m_CopiedPaths.clear();
    m_CutPaths.clear();
    m_IsCutOperation = false;

    auto selection = m_TreeView.get_selection();
    if (!selection) return;

    auto rows = selection->get_selected_rows();
    std::string uri_list = "";

    for (const auto& path : rows) {
        auto iter = m_TreeModel->get_iter(path);
        if (iter) {
            bool is_parent = (*iter)[m_Columns.m_col_is_parent_link];
            if (!is_parent) {
                Glib::ustring p = (*iter)[m_Columns.m_col_path];
                std::string path_str = p.raw();
                m_CopiedPaths.push_back(path_str);

                auto file = Gio::File::create_for_path(path_str);
                uri_list += file->get_uri() + "\r\n";
            }
        }
    }

    if (!uri_list.empty()) {
        auto clipboard = m_TreeView.get_clipboard();
        auto bytes = Glib::Bytes::create(uri_list.data(), uri_list.size());
        auto provider = Gdk::ContentProvider::create("text/uri-list", bytes);
        clipboard->set_content(provider);
    }
}

/**
 * @brief Schneidet die gewählten Einträge für das Verschieben aus.
 */
void FileExplorer::execute_cut() {
    m_CopiedPaths.clear();
    m_CutPaths.clear();
    m_IsCutOperation = true;

    auto selection = m_TreeView.get_selection();
    if (!selection) return;

    auto rows = selection->get_selected_rows();
    std::string uri_list = "";

    for (const auto& path : rows) {
        auto iter = m_TreeModel->get_iter(path);
        if (iter) {
            bool is_parent = (*iter)[m_Columns.m_col_is_parent_link];
            if (!is_parent) {
                Glib::ustring p = (*iter)[m_Columns.m_col_path];
                std::string path_str = p.raw();
                m_CutPaths.push_back(path_str);

                auto file = Gio::File::create_for_path(path_str);
                uri_list += file->get_uri() + "\r\n";
            }
        }
    }

    if (!uri_list.empty()) {
        auto clipboard = m_TreeView.get_clipboard();
        auto bytes = Glib::Bytes::create(uri_list.data(), uri_list.size());
        auto provider = Gdk::ContentProvider::create("text/uri-list", bytes);
        clipboard->set_content(provider);
    }
}

/**
 * @brief Fügt die Dateielemente aus der Zwischenablage ein.
 */
void FileExplorer::execute_paste() {
    try {
        if (m_IsCutOperation && !m_CutPaths.empty()) {
            for (const auto& src_path : m_CutPaths) {
                std::filesystem::path src(src_path);
                if (!std::filesystem::exists(src)) continue;
                std::filesystem::path dest = std::filesystem::path(m_RootPath) / src.filename();
                if (src != dest) {
                    std::filesystem::rename(src, dest);
                }
            }
            m_CutPaths.clear();
            m_IsCutOperation = false;
        } else if (!m_CopiedPaths.empty()) {
            for (const auto& src_path : m_CopiedPaths) {
                std::filesystem::path src(src_path);
                if (!std::filesystem::exists(src)) continue;
                std::filesystem::path dest = std::filesystem::path(m_RootPath) / src.filename();

                if (src == dest) continue;

                if (std::filesystem::is_directory(src)) {
                    std::filesystem::copy(src, dest, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing);
                } else {
                    std::filesystem::copy_file(src, dest, std::filesystem::copy_options::overwrite_existing);
                }
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[!] Fehler beim Einfügen (Paste): " << e.what() << std::endl;
    }
}

/**
 * @brief Konfiguriert Drag-and-Drop Quelle und Ziel am TreeView.
 */
void FileExplorer::setup_drag_and_drop() {
    auto drag_source = Gtk::DragSource::create();
    drag_source->set_actions(Gdk::DragAction::COPY | Gdk::DragAction::MOVE);

    drag_source->signal_prepare().connect([this](double, double) -> Glib::RefPtr<Gdk::ContentProvider> {
        auto selection = m_TreeView.get_selection();
        if (!selection) return Glib::RefPtr<Gdk::ContentProvider>();

        auto rows = selection->get_selected_rows();
        std::string uri_list = "";
        for (const auto& path : rows) {
            auto iter = m_TreeModel->get_iter(path);
            if (iter) {
                bool is_parent = (*iter)[m_Columns.m_col_is_parent_link];
                if (!is_parent) {
                    Glib::ustring p = (*iter)[m_Columns.m_col_path];
                    auto file = Gio::File::create_for_path(p.raw());
                    uri_list += file->get_uri() + "\r\n";
                }
            }
        }
        if (uri_list.empty()) return Glib::RefPtr<Gdk::ContentProvider>();
        
        auto bytes = Glib::Bytes::create(uri_list.data(), uri_list.size());
        return Gdk::ContentProvider::create("text/uri-list", bytes);
    }, false);
    m_TreeView.add_controller(drag_source);

    auto drop_target = Gtk::DropTarget::create(GDK_TYPE_FILE_LIST, Gdk::DragAction::COPY | Gdk::DragAction::MOVE);
    drop_target->signal_drop().connect([this](const Glib::ValueBase& value, double x, double y) -> bool {
        try {
            if (!value.gobj()) return false;

            int bin_x = 0, bin_y = 0;
            m_TreeView.convert_widget_to_bin_window_coords(static_cast<int>(x), static_cast<int>(y), bin_x, bin_y);

            Gtk::TreeModel::Path tree_path;
            Gtk::TreeViewColumn* col = nullptr;
            int cx = 0, cy = 0;

            bool found_row = m_TreeView.get_path_at_pos(bin_x, bin_y, tree_path, col, cx, cy);
            if (!found_row) {
                return false;
            }

            std::string target_dir = m_RootPath;
            auto iter = m_TreeModel->get_iter(tree_path);
            if (!iter) return false;

            bool is_file = (*iter)[m_Columns.m_col_is_file];
            bool is_parent = (*iter)[m_Columns.m_col_is_parent_link];
            Glib::ustring row_path_ustring = (*iter)[m_Columns.m_col_path];
            std::string row_path = row_path_ustring.raw();
            
            if (is_parent) {
                target_dir = row_path;
            } else if (!is_file) {
                target_dir = row_path;
            } else {
                std::filesystem::path p(row_path);
                target_dir = p.parent_path().string();
            }

            if (G_VALUE_HOLDS(value.gobj(), GDK_TYPE_FILE_LIST)) {
                auto file_list = static_cast<GdkFileList*>(g_value_get_boxed(value.gobj()));
                if (file_list) {
                    GSList* files = gdk_file_list_get_files(file_list);
                    bool success = false;
                    for (GSList* l = files; l != nullptr; l = l->next) {
                        GFile* gfile = G_FILE(l->data);
                        if (gfile) {
                            char* path_str = g_file_get_path(gfile);
                            if (path_str) {
                                std::filesystem::path src(path_str);
                                g_free(path_str);
                                
                                if (std::filesystem::exists(src)) {
                                    std::filesystem::path dest = std::filesystem::path(target_dir) / src.filename();
                                    
                                    if (src == dest) continue;

                                    if (src.parent_path() != std::filesystem::path(target_dir)) {
                                        if (std::filesystem::exists(dest)) {
                                            try {
                                                auto gdest = Gio::File::create_for_path(dest.string());
                                                if (gdest && gdest->query_exists()) {
                                                    gdest->trash();
                                                }
                                            } catch (...) {
                                                std::filesystem::remove(dest);
                                            }
                                        }
                                        std::filesystem::rename(src, dest);
                                        success = true;
                                    }
                                }
                            }
                        }
                    }
                    return success;
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "[!] Drag & Drop Fehler: " << e.what() << std::endl;
        } catch (...) {}
        return false;
    }, false);
    m_TreeView.add_controller(drop_target);
}

/**
 * @brief Sammelt alle expandierten TreeView-Pfade.
 * @param parent_path Zu untersuchender Pfad.
 * @param expanded_paths Speicherziel für aufgeklappte Pfade.
 */
void FileExplorer::save_expanded_state(const Gtk::TreeModel::Path& parent_path, std::vector<Gtk::TreeModel::Path>& expanded_paths) {
    auto children = parent_path ? m_TreeModel->get_iter(parent_path)->children() : m_TreeModel->children();
    for (auto iter = children.begin(); iter != children.end(); ++iter) {
        auto path = m_TreeModel->get_path(iter);
        if (m_TreeView.row_expanded(path)) {
            expanded_paths.push_back(path);
            save_expanded_state(path, expanded_paths);
        }
    }
}

/**
 * @brief Klappt die zuvor gesicherten Pfade im TreeView wieder auf.
 * @param expanded_paths Liste zuvor geöffneter Pfade.
 */
void FileExplorer::restore_expanded_state(const std::vector<Gtk::TreeModel::Path>& expanded_paths) {
    for (const auto& path : expanded_paths) {
        m_TreeView.expand_row(path, false);
    }
}

/**
 * @brief Baut den Baum neu auf unter Erhalt des aktuellen Aufklappzustands und aktualisiert den Git-Status.
 */
void FileExplorer::refresh_tree() {
    if (auto selection = m_TreeView.get_selection()) {
        selection->unselect_all();
    }

    std::vector<Gtk::TreeModel::Path> expanded_paths;
    save_expanded_state(Gtk::TreeModel::Path(), expanded_paths);
    m_TreeModel->clear();
    refresh_git_status();
    populate_tree(m_RootPath, Gtk::TreeModel::iterator());
    restore_expanded_state(expanded_paths);
}

/**
 * @brief Registriert Verzeichnisüberwachungen für automatische Aktualisierung bei Dateisystemänderungen.
 * @param directory_path Zu überwachender Ordnerpfad.
 */
void FileExplorer::setup_recursive_monitor(const std::string& directory_path) {
    try {
        auto dir = Gio::File::create_for_path(directory_path);
        auto monitor = dir->monitor_directory(Gio::FileMonitorFlags::NONE);
        monitor->signal_changed().connect(
            sigc::mem_fun(*this, &FileExplorer::on_directory_changed)
        );
        m_DirectoryMonitors.push_back(monitor);

        auto enumerator = dir->enumerate_children(G_FILE_ATTRIBUTE_STANDARD_NAME "," G_FILE_ATTRIBUTE_STANDARD_TYPE);
        while (true) {
            auto file_info = enumerator->next_file();
            if (!file_info) break;
            std::string name = file_info->get_name();
            if (name[0] == '.') continue;
            if (file_info->get_file_type() == Gio::FileType::DIRECTORY) {
                setup_recursive_monitor(directory_path + "/" + name);
            }
        }
    } catch (const Glib::Error&) {}
}

/**
 * @brief Reagiert auf Dateisystemereignisse und stößt einen verzögerten Refresh an.
 * @param event_type Art des FileMonitor-Ereignisses.
 */
void FileExplorer::on_directory_changed(const Glib::RefPtr<Gio::File>&, const Glib::RefPtr<Gio::File>&, Gio::FileMonitor::Event event_type) {
    if (event_type == Gio::FileMonitor::Event::CREATED ||
        event_type == Gio::FileMonitor::Event::DELETED ||
        event_type == Gio::FileMonitor::Event::CHANGES_DONE_HINT ||
        event_type == Gio::FileMonitor::Event::ATTRIBUTE_CHANGED) {
        
        if (!m_RefreshPending) {
            m_RefreshPending = true;
            Glib::signal_idle().connect([this]() {
                m_RefreshPending = false;
                refresh_tree();
                
                if (m_OnContentChanged) {
                    m_OnContentChanged();
                }
                
                return false;
            });
        }
    }
}

/**
 * @brief Wandelt Byteangaben in menschenlesbare Formate (B, KB, MB) um.
 * @param size_bytes Bytegröße.
 * @return Formatierter String.
 */
std::string FileExplorer::format_file_size(uint64_t size_bytes) {
    if (size_bytes < 1024) {
        return std::to_string(size_bytes) + "B";
    } else if (size_bytes < 1024 * 1024) {
        std::ostringstream stream;
        stream << std::fixed << std::setprecision(1) << (static_cast<double>(size_bytes) / 1024.0) << " KB";
        return stream.str();
    } else {
        std::ostringstream stream;
        stream << std::fixed << std::setprecision(1) << (static_cast<double>(size_bytes) / (1024.0 * 1024.0)) << " MB";
        return stream.str();
    }
}

/**
 * @brief Markiert eine Datei als modifiziert und hebt sie optisch hervor.
 * @param filepath Pfad der Datei.
 */
void FileExplorer::mark_file_touched(const std::string& filepath) {
    m_TouchedFiles.insert(filepath);
    auto children = m_TreeModel->children();
    for (auto iter = children.begin(); iter != children.end(); ++iter) {
        auto row = *iter;
        Glib::ustring path = row[m_Columns.m_col_path];
        if (path == filepath || path.find(filepath) != std::string::npos) {
            row[m_Columns.m_col_touched] = true;
        }
    }
}

/**
 * @brief Setzt alle Markierungen modifizierter Dateien zurück.
 */
void FileExplorer::clear_touched_files() {
    m_TouchedFiles.clear();
    auto children = m_TreeModel->children();
    for (auto iter = children.begin(); iter != children.end(); ++iter) {
        auto row = *iter;
        row[m_Columns.m_col_touched] = false;
    }
}

/**
 * @brief Liest Verzeichnisinhalte ein und hängt diese inklusive Git-Status an das TreeModel an.
 * @param directory_path Einzulesender Ordnerpfad.
 * @param parent_iter Eltern-Iterator im Baummodell.
 */
void FileExplorer::populate_tree(const std::string& directory_path, const Gtk::TreeModel::iterator& parent_iter) {
    try {
        std::filesystem::path dir_path(directory_path);
        if (!std::filesystem::exists(dir_path) || !std::filesystem::is_directory(dir_path)) {
            return;
        }

        if (!parent_iter) {
            if (dir_path.has_parent_path()) {
                auto parent_path = dir_path.parent_path().string();
                auto iter = m_TreeModel->append();
                auto row = *iter;
                row[m_Columns.m_col_name] = _(".. (übergeordnetes Verzeichnis)");
                row[m_Columns.m_col_path] = parent_path;
                row[m_Columns.m_col_is_file] = false;
                row[m_Columns.m_col_is_parent_link] = true;
                row[m_Columns.m_col_touched] = false;
                row[m_Columns.m_col_timestamp] = "";
                row[m_Columns.m_col_size] = "";
                row[m_Columns.m_col_git_status] = "";
                row[m_Columns.m_col_git_desc] = "";
            }
        }

        std::vector<std::filesystem::directory_entry> entries;
        for (const auto& entry : std::filesystem::directory_iterator(dir_path)) {
            auto path = entry.path();
            std::string name = path.filename().string();
            if (!name.empty() && name[0] == '.') continue;
            entries.push_back(entry);
        }

        auto to_lower = [](const std::string& s) {
            std::string lower = s;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return lower;
        };

        // Zuerst Verzeichnisse, danach Dateien; jeweils alphabetisch (case-insensitive)
        std::sort(entries.begin(), entries.end(), [&](const std::filesystem::directory_entry& a, const std::filesystem::directory_entry& b) {
            std::error_code ec_a, ec_b;
            bool a_is_dir = a.is_directory(ec_a);
            bool b_is_dir = b.is_directory(ec_b);
            if (a_is_dir != b_is_dir) {
                return a_is_dir;
            }
            std::string name_a = a.path().filename().string();
            std::string name_b = b.path().filename().string();
            std::string lower_a = to_lower(name_a);
            std::string lower_b = to_lower(name_b);
            if (lower_a != lower_b) {
                return lower_a < lower_b;
            }
            return name_a < name_b;
        });

        for (const auto& entry : entries) {
            auto path = entry.path();
            std::string name = path.filename().string();

            std::string full_path = path.string();
            std::error_code ec_dir;
            bool is_dir = entry.is_directory(ec_dir);

            Glib::ustring time_formatted = "";
            Glib::ustring size_formatted = "";

            if (!is_dir) {
                try {
                    auto ftime = entry.last_write_time();
                    auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                        ftime - decltype(ftime)::clock::now() + std::chrono::system_clock::now()
                    );
                    std::time_t cftime = std::chrono::system_clock::to_time_t(sctp);
                    std::tm* tm = std::localtime(&cftime);
                    std::ostringstream oss;
                    oss << std::put_time(tm, "%d.%m.%Y %H:%M");
                    time_formatted = oss.str();
                } catch (...) {}

                try {
                    uint64_t size_bytes = entry.file_size();
                    size_formatted = format_file_size(size_bytes);
                } catch (...) {}
            }

            // Git-Status für diesen Dateibaumeintrag auflösen
            std::string git_code = "";
            std::string git_desc = "";
            std::string norm_full_path;
            try {
                norm_full_path = std::filesystem::path(full_path).lexically_normal().string();
            } catch (...) {
                norm_full_path = full_path;
            }

            if (!is_dir) {
                auto git_it = m_GitFileStatusMap.find(norm_full_path);
                if (git_it != m_GitFileStatusMap.end()) {
                    git_code = core::GitParser::statusToShortCode(git_it->second);
                    git_desc = core::GitParser::statusToString(git_it->second);
                }
            } else {
                if (m_GitModifiedDirs.find(norm_full_path) != m_GitModifiedDirs.end()) {
                    git_code = "•";
                    git_desc = _("Enthält modifizierte Dateien");
                }
            }

            Gtk::TreeModel::iterator iter;
            if (!parent_iter) {
                iter = m_TreeModel->append();
            } else {
                iter = m_TreeModel->append(parent_iter->children());
            }

            auto row = *iter;
            row[m_Columns.m_col_name] = name;
            row[m_Columns.m_col_path] = full_path;
            row[m_Columns.m_col_is_file] = !is_dir;
            row[m_Columns.m_col_is_parent_link] = false;
            row[m_Columns.m_col_timestamp] = time_formatted;
            row[m_Columns.m_col_size] = size_formatted;
            row[m_Columns.m_col_git_status] = git_code;
            row[m_Columns.m_col_git_desc] = git_desc;

            bool is_touched = (m_TouchedFiles.find(full_path) != m_TouchedFiles.end());
            row[m_Columns.m_col_touched] = is_touched;

            if (is_dir) {
                populate_tree(full_path, iter);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[!] Fehler beim Lesen von " << directory_path << ": " << e.what() << std::endl;
    }
}

/**
 * @brief Behandelt Aktivierungsaktionen wie Doppelklick auf Zeilen.
 * @param path Ausgewählter Modell-Pfad.
 * @param column Ausgewählte Spalte.
 */
void FileExplorer::on_row_activated(const Gtk::TreeModel::Path& path, Gtk::TreeViewColumn* column) {
    auto iter = m_TreeModel->get_iter(path);
    if (!iter) return;

    auto row = *iter;
    bool is_file = row[m_Columns.m_col_is_file];
    bool is_parent_link = row[m_Columns.m_col_is_parent_link];
    Glib::ustring path_ustring = row[m_Columns.m_col_path];
    std::string target_path = path_ustring.raw();

    if (is_parent_link) {
        set_root_path(target_path);
    } else if (is_file) {
        if (column == m_ColGit) {
            if (m_GitController.isGitRepo()) {
                try {
                    auto rel = std::filesystem::relative(target_path, m_RootPath).string();
                    if (rel.rfind("..", 0) != 0) {
                        if (m_OnDiffRequested) {
                            m_OnDiffRequested(target_path);
                        }
                    }
                } catch (...) {}
            }
            return;
        }

        if (m_OnFileSelected) {
            m_OnFileSelected(target_path);
        }
    }
}

/**
 * @brief Erstellt die Aktionsgruppe und Aktionen für das Kontextmenü.
 */
void FileExplorer::setup_context_menu() {
    m_ActionGroup = Gio::SimpleActionGroup::create();

    auto get_selected_paths = [this]() {
        std::vector<std::string> paths;
        auto selection = m_TreeView.get_selection();
        if (selection) {
            auto rows = selection->get_selected_rows();
            for (const auto& p_idx : rows) {
                auto iter = m_TreeModel->get_iter(p_idx);
                if (iter) {
                    bool is_parent = (*iter)[m_Columns.m_col_is_parent_link];
                    if (!is_parent) {
                        Glib::ustring p = (*iter)[m_Columns.m_col_path];
                        paths.push_back(p.raw());
                    }
                }
            }
        }
        return paths;
    };

    auto get_target_directory = [this, get_selected_paths]() {
        auto paths = get_selected_paths();
        if (!paths.empty()) {
            std::filesystem::path p(paths[0]);
            if (std::filesystem::is_directory(p)) {
                return p.string();
            } else if (std::filesystem::exists(p)) {
                return p.parent_path().string();
            }
        }
        return m_RootPath;
    };

    m_ActionGroup->add_action("open", [this, get_selected_paths]() {
        auto paths = get_selected_paths();
        if (!paths.empty()) execute_open(paths[0]);
    });

    m_ActionGroup->add_action("diff", [this, get_selected_paths]() {
        auto paths = get_selected_paths();
        if (!paths.empty() && m_GitController.isGitRepo()) {
            try {
                auto rel = std::filesystem::relative(paths[0], m_RootPath).string();
                if (rel.rfind("..", 0) != 0 && m_OnDiffRequested) {
                    m_OnDiffRequested(paths[0]);
                }
            } catch (...) {}
        }
    });

    m_ActionGroup->add_action("save-as", [this, get_selected_paths]() {
        auto paths = get_selected_paths();
        if (!paths.empty()) execute_save_as(paths[0]);
    });

    m_ActionGroup->add_action("rename", [this, get_selected_paths]() {
        auto paths = get_selected_paths();
        if (!paths.empty()) execute_rename(paths[0]);
    });

    m_ActionGroup->add_action("new-file", [this, get_target_directory]() {
        execute_new_file(get_target_directory());
    });

    m_ActionGroup->add_action("new-folder", [this, get_target_directory]() {
        execute_new_folder(get_target_directory());
    });

    m_ActionGroup->add_action("copy", [this]() {
        execute_copy();
    });

    m_ActionGroup->add_action("cut", [this]() {
        execute_cut();
    });

    m_ActionGroup->add_action("paste", [this]() {
        execute_paste();
    });

    m_ActionGroup->add_action("delete", [this, get_selected_paths]() {
        auto paths = get_selected_paths();
        execute_delete_multiple(paths);
    });

    if (m_PopoverMenu) {
        m_PopoverMenu->insert_action_group("fe", m_ActionGroup);
    }
}

/**
 * @brief Signal-Handler für das Öffnen des Kontextmenüs per Rechtsklick.
 * @param x Klickposition horizontal.
 * @param y Klickposition vertikal.
 */
void FileExplorer::on_right_click_gesture(int, double x, double y) {
    auto selection = m_TreeView.get_selection();
    if (!selection) return;

    int bin_x = 0, bin_y = 0;
    m_TreeView.convert_widget_to_bin_window_coords(static_cast<int>(x), static_cast<int>(y), bin_x, bin_y);

    Gtk::TreeModel::Path tree_path;
    Gtk::TreeViewColumn* column = nullptr;
    int cell_x = 0, cell_y = 0;
    bool hit_row = m_TreeView.get_path_at_pos(bin_x, bin_y, tree_path, column, cell_x, cell_y);

    if (hit_row) {
        if (!selection->is_selected(tree_path)) {
            selection->unselect_all();
            selection->select(tree_path);
        }
    } else {
        selection->unselect_all();
    }

    auto rows = selection->get_selected_rows();
    std::set<std::string> selected_paths_set;
    bool single_is_file = false;

    for (const auto& p_idx : rows) {
        auto iter = m_TreeModel->get_iter(p_idx);
        if (iter) {
            bool is_parent = (*iter)[m_Columns.m_col_is_parent_link];
            if (!is_parent) {
                Glib::ustring p = (*iter)[m_Columns.m_col_path];
                selected_paths_set.insert(p.raw());
                if (rows.size() == 1) {
                    single_is_file = (*iter)[m_Columns.m_col_is_file];
                }
            }
        }
    }

    m_ContextMenuTargetPaths = std::vector<std::string>(selected_paths_set.begin(), selected_paths_set.end());

    auto menu = Gio::Menu::create();

    if (m_ContextMenuTargetPaths.size() == 1) {
        if (single_is_file) {
            menu->append(_("Öffnen\tCtrl+O"), "fe.open");
            if (m_GitController.isGitRepo()) {
                menu->append(_("Git Diff anzeigen"), "fe.diff");
            }
            menu->append(_("Speichern als...\tCtrl+S"), "fe.save-as");
        }
        menu->append(_("Umbenennen...\tCtrl+R"), "fe.rename");
    }

    auto submenu_new = Gio::Menu::create();
    submenu_new->append(_("Neue Datei..."), "fe.new-file");
    submenu_new->append(_("Neuer Ordner..."), "fe.new-folder");
    menu->append_submenu(_("Neu\tCtrl+N"), submenu_new);

    if (!m_ContextMenuTargetPaths.empty()) {
        menu->append(_("Kopieren\tCtrl+C"), "fe.copy");
        menu->append(_("Ausschneiden\tCtrl+X"), "fe.cut");
    }

    if (!m_CopiedPaths.empty() || !m_CutPaths.empty()) {
        menu->append(_("Einfügen\tCtrl+V"), "fe.paste");
    }

    if (!m_ContextMenuTargetPaths.empty()) {
        std::string delete_label = m_ContextMenuTargetPaths.size() > 1 
            ? std::string(_("Ausgewählte löschen (")) + std::to_string(m_ContextMenuTargetPaths.size()) + ")\tEntf" 
            : _("Löschen\tEntf");
        menu->append(delete_label, "fe.delete");
    }

    if (m_PopoverMenu) {
        m_PopoverMenu->set_menu_model(menu);

        Gdk::Rectangle rect;
        rect.set_x(static_cast<int>(x));
        rect.set_y(static_cast<int>(y) + 15);
        rect.set_width(1);
        rect.set_height(1);
        m_PopoverMenu->set_pointing_to(rect);

        m_PopoverMenu->popup();
    }
}

/**
 * @brief Öffnet einen Eingabedialog zum Erstellen einer neuen Datei.
 * @param parent_dir Zielverzeichnis der neuen Datei.
 */
void FileExplorer::execute_new_file(const std::string& parent_dir) {
    auto dialog = new Gtk::Window();
    dialog->set_title(_("Neue Datei erstellen"));
    dialog->set_default_size(350, 120);
    dialog->set_modal(true);

    if (auto parent_win = dynamic_cast<Gtk::Window*>(get_root())) {
        dialog->set_transient_for(*parent_win);
    }

    auto box = Gtk::manage(new Gtk::Box(Gtk::Orientation::VERTICAL, 10));
    box->set_margin(15);
    dialog->set_child(*box);

    auto entry = Gtk::manage(new Gtk::Entry());
    entry->set_placeholder_text(_("Dateiname (z.B. neu.cpp)"));
    entry->set_tooltip_text(_("Dateinamen für die neue Datei eingeben (z. B. main.cpp)"));
    entry->set_activates_default(true);
    box->append(*entry);

    auto btnBox = Gtk::manage(new Gtk::Box(Gtk::Orientation::HORIZONTAL, 10));
    btnBox->set_halign(Gtk::Align::END);
    auto btnCancel = Gtk::manage(new Gtk::Button(_("Abbrechen")));
    btnCancel->set_tooltip_text(_("Erstellung der Datei abbrechen"));
    auto btnOk = Gtk::manage(new Gtk::Button(_("Erstellen")));
    btnOk->set_tooltip_text(_("Neue Datei anlegen und im Editor öffnen"));

    btnCancel->signal_clicked().connect([dialog]() {
        dialog->close();
        delete dialog;
    });

    btnOk->signal_clicked().connect([this, dialog, entry, parent_dir]() {
        std::string name = entry->get_text();
        if (!name.empty()) {
            std::filesystem::path new_path = std::filesystem::path(parent_dir) / name;
            try {
                std::ofstream ofs(new_path);
                ofs.close();
                execute_open(new_path.string());
            } catch (const std::exception& e) {
                std::cerr << _("[!] Fehler beim Erstellen der Datei: ") << e.what() << std::endl;
            }
        }
        dialog->close();
        delete dialog;
    });

    btnBox->append(*btnCancel);
    btnBox->append(*btnOk);
    box->append(*btnBox);
    dialog->present();
}

/**
 * @brief Öffnet einen Dialog zur Erstellung eines neuen Verzeichnisses.
 * @param parent_dir Zielverzeichnis.
 */
void FileExplorer::execute_new_folder(const std::string& parent_dir) {
    auto dialog = new Gtk::Window();
    dialog->set_title(_("Neuen Ordner erstellen"));
    dialog->set_default_size(350, 120);
    dialog->set_modal(true);

    if (auto parent_win = dynamic_cast<Gtk::Window*>(get_root())) {
        dialog->set_transient_for(*parent_win);
    }

    auto box = Gtk::manage(new Gtk::Box(Gtk::Orientation::VERTICAL, 10));
    box->set_margin(15);
    dialog->set_child(*box);

    auto entry = Gtk::manage(new Gtk::Entry());
    entry->set_placeholder_text(_("Ordnername"));
    entry->set_tooltip_text(_("Ordnernamen eingeben"));
    entry->set_activates_default(true);
    box->append(*entry);

    auto btnBox = Gtk::manage(new Gtk::Box(Gtk::Orientation::HORIZONTAL, 10));
    btnBox->set_halign(Gtk::Align::END);
    auto btnCancel = Gtk::manage(new Gtk::Button(_("Abbrechen")));
    btnCancel->set_tooltip_text(_("Erstellung des Ordners abbrechen"));
    auto btnOk = Gtk::manage(new Gtk::Button(_("Erstellen")));
    btnOk->set_tooltip_text(_("Neuen Ordner im Projektverzeichnis anlegen"));

    btnCancel->signal_clicked().connect([dialog]() {
        dialog->close();
        delete dialog;
    });

    btnOk->signal_clicked().connect([this, dialog, entry, parent_dir]() {
        std::string name = entry->get_text();
        if (!name.empty()) {
            std::filesystem::path new_path = std::filesystem::path(parent_dir) / name;
            try {
                std::filesystem::create_directories(new_path);
            } catch (const std::exception& e) {
                std::cerr << _("[!] Fehler beim Erstellen des Ordners: ") << e.what() << std::endl;
            }
        }
        dialog->close();
        delete dialog;
    });

    btnBox->append(*btnCancel);
    btnBox->append(*btnOk);
    box->append(*btnBox);
    dialog->present();
}

/**
 * @brief Öffnet einen Dialog zum Kopieren/Speichern der Datei an einem anderen Ort.
 * @param filepath Pfad der Quelldatei.
 */
void FileExplorer::execute_save_as(const std::string& filepath) {
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(_("Datei kopieren / Speichern als..."));
    dialog->set_initial_file(Gio::File::create_for_path(filepath));

    Gtk::Window* parent_win = nullptr;
    if (auto root = get_root()) {
        parent_win = dynamic_cast<Gtk::Window*>(root);
    }
    if (!parent_win) return;

    dialog->save(*parent_win, [this, filepath, dialog](const Glib::RefPtr<Gio::AsyncResult>& result) {
        try {
            auto file = dialog->save_finish(result);
            if (file) {
                std::string destPath = file->get_path();
                std::filesystem::copy_file(filepath, destPath, std::filesystem::copy_options::overwrite_existing);
            }
        } catch (...) {}
    });
}

/**
 * @brief Öffnet einen Dialog zur Umbenennung einer Datei oder eines Ordners.
 * @param filepath Vollständiger Pfad der umzubenennenden Datei.
 */
void FileExplorer::execute_rename(const std::string& filepath) {
    auto dialog = new Gtk::Window();
    dialog->set_title(_("Datei umbenennen"));
    dialog->set_default_size(350, 120);
    dialog->set_modal(true);

    Gtk::Window* parent_win = nullptr;
    if (auto root = get_root()) {
        parent_win = dynamic_cast<Gtk::Window*>(root);
    }
    if (parent_win) {
        dialog->set_transient_for(*parent_win);
    }

    auto box = Gtk::manage(new Gtk::Box(Gtk::Orientation::VERTICAL, 10));
    box->set_margin(15);
    dialog->set_child(*box);

    auto entry = Gtk::manage(new Gtk::Entry());
    std::filesystem::path fs_path(filepath);
    std::string current_name = fs_path.filename().string();
    entry->set_text(current_name);
    entry->set_tooltip_text(_("Neuen Namen für die Datei oder den Ordner eingeben"));
    entry->set_activates_default(true);
    box->append(*entry);

    auto btnBox = Gtk::manage(new Gtk::Box(Gtk::Orientation::HORIZONTAL, 10));
    btnBox->set_halign(Gtk::Align::END);
    auto btnCancel = Gtk::manage(new Gtk::Button(_("Abbrechen")));
    btnCancel->set_tooltip_text(_("Umbenennung abbrechen"));
    auto btnOk = Gtk::manage(new Gtk::Button(_("Umbenennen")));
    btnOk->set_tooltip_text(_("Datei oder Ordner umbenennen"));

    btnCancel->signal_clicked().connect([dialog]() {
        dialog->close();
        delete dialog;
    });

    btnOk->signal_clicked().connect([this, dialog, entry, filepath]() {
        std::string new_name = entry->get_text();
        if (!new_name.empty()) {
            std::filesystem::path old_path(filepath);
            std::filesystem::path new_path = old_path.parent_path() / new_name;
            try {
                std::filesystem::rename(old_path, new_path);
            } catch (const std::exception& e) {
                std::cerr << _("[!] Fehler beim Umbenennen: ") << e.what() << std::endl;
            }
        }
        dialog->close();
        delete dialog;
    });

    btnBox->append(*btnCancel);
    btnBox->append(*btnOk);
    box->append(*btnBox);
    dialog->present();
}

/**
 * @brief Löscht eine einzelne Datei oder ein Verzeichnis (verschiebt in Papierkorb).
 * @param filepath Zu löschender Pfad.
 */
void FileExplorer::execute_delete(const std::string& filepath) {
    execute_delete_multiple({filepath});
}

/**
 * @brief Verschiebt eine Liste von Dateien oder Verzeichnissen in den Papierkorb.
 * @param paths Liste der zu löschenden Pfade.
 */
void FileExplorer::execute_delete_multiple(const std::vector<std::string>& paths) {
    if (paths.empty()) return;

    try {
        for (const auto& p : paths) {
            auto gfile = Gio::File::create_for_path(p);
            if (gfile && gfile->query_exists()) {
                gfile->trash();
            }
        }
    } catch (const Glib::Error& e) {
        std::cerr << _("[!] Fehler beim Verschieben in den Papierkorb (GLib): ") << e.what() << std::endl;
    } catch (const std::exception& e) {
        std::cerr << _("[!] Fehler beim Verschieben in den Papierkorb: ") << e.what() << std::endl;
    }
}

void FileExplorer::set_on_content_changed(std::function<void()> callback) {
    m_OnContentChanged = callback;
}
