/**
 * @file GitPanel.cpp
 * @brief Implementierung der Klasse GitPanel für interaktive Git-Operationen, Branching und Remote-Sync.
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

#include "gui/GitPanel.hpp"
#include "gui/dialogs/MergeBranchDialog.hpp"
#include "core/LogManager.h"
#include "core/I18n.h"
#include "ConfigManager.hpp"
#include "IniConfig.hpp"
#include "core/GeminiClient.hpp"
#include <glibmm/keyfile.h>
#include <filesystem>
#include <iostream>
#include <thread>
#include <cstdlib>
#include <vector>

// Statischer Cache zur Vermeidung redundanter Schreibvorgänge
static int s_last_width_file = -1;
static int s_last_width_status = -1;
static std::vector<int> s_last_order;

namespace gui {

GitPanel::GitPanel(const std::string& repoPath)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 6),
      m_git_controller(repoPath) {
    m_is_loading_columns = true;
    set_name("GitPanel");
    set_margin(6);

    setup_ui();
    setup_tree_columns();
    setup_context_menu();

    load_column_order_from_ini();
    m_is_loading_columns = false;

    Glib::signal_idle().connect_once([this]() {
        load_column_order_from_ini();
    });

    refresh();
}

void GitPanel::setup_ui() {
    // 0. Container für Initialisierung, falls noch kein Git-Repository existiert
    m_no_repo_box.set_margin(16);
    m_no_repo_box.set_halign(Gtk::Align::CENTER);
    m_no_repo_box.set_valign(Gtk::Align::CENTER);
    m_lbl_no_repo.set_text(_("Dieses Projekt ist noch kein Git-Repository."));
    m_btn_init_repo.set_label(_("Git-Repository initialisieren"));
    m_btn_init_repo.add_css_class("suggested-action");
    m_btn_init_repo.set_tooltip_text(_("Erstellt ein neues Git-Repository im Projektordner (git init)"));
    m_btn_init_repo.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::init_repo));
    m_no_repo_box.append(m_lbl_no_repo);
    m_no_repo_box.append(m_btn_init_repo);
    m_no_repo_box.set_visible(false);
    append(m_no_repo_box);

    // 1. Branch-Zeile: DropDown + Neuer Branch + Merge + Refresh
    m_branch_dropdown.set_hexpand(true);
    m_branch_dropdown.set_tooltip_text(_("Aktiven Git-Branch auswählen oder wechseln"));
    m_branch_dropdown.property_selected().signal_changed().connect(
        sigc::mem_fun(*this, &GitPanel::on_branch_selected)
    );

    m_btn_new_branch.set_tooltip_text(_("Neuen Branch erstellen..."));
    m_btn_new_branch.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::on_new_branch_clicked));

    m_btn_merge.set_tooltip_text(_("Branches zusammenführen (Git Merge)..."));
    m_btn_merge.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::on_merge_clicked));

    m_btn_refresh.set_tooltip_text(_("Git-Status aktualisieren"));
    m_btn_refresh.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::refresh));

    m_branch_box.append(m_branch_dropdown);
    m_branch_box.append(m_btn_new_branch);
    m_branch_box.append(m_btn_merge);
    m_branch_box.append(m_btn_refresh);
    append(m_branch_box);

    // 2. Remote-Sync-Zeile: Fetch, Pull, Push + Sync-Status
    m_btn_fetch.set_label(_("Fetch"));
    m_btn_fetch.set_tooltip_text(_("Remote-Branches abrufen (git fetch)"));
    m_btn_fetch.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::on_fetch_clicked));

    m_btn_pull.set_label(_("⬇ Pull"));
    m_btn_pull.set_tooltip_text(_("Änderungen vom Remote-Repository holen (git pull)"));
    m_btn_pull.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::on_pull_clicked));

    m_btn_push.set_label(_("⬆ Push"));
    m_btn_push.set_tooltip_text(_("Lokale Commits an Remote übertragen (git push)"));
    m_btn_push.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::on_push_clicked));

    m_lbl_sync_info.set_hexpand(true);
    m_lbl_sync_info.set_halign(Gtk::Align::END);

    m_remote_box.append(m_btn_fetch);
    m_remote_box.append(m_btn_pull);
    m_remote_box.append(m_btn_push);
    m_remote_box.append(m_lbl_sync_info);
    append(m_remote_box);

    // 3. Staging-Aktionszeile
    m_lbl_staging_title.set_text(_("Staging:"));
    m_lbl_staging_title.set_hexpand(true);
    m_btn_stage_all.set_label(_("+ Alle"));
    m_btn_stage_all.set_tooltip_text(_("Alle geänderten Dateien stagen (git add -A)"));
    m_btn_stage_all.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::on_stage_all_clicked));

    m_btn_unstage_all.set_label(_("- Alle"));
    m_btn_unstage_all.set_tooltip_text(_("Alle Dateien aus dem Staging-Bereich entfernen"));
    m_btn_unstage_all.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::on_unstage_all_clicked));

    m_staging_box.append(m_lbl_staging_title);
    m_staging_box.append(m_btn_stage_all);
    m_staging_box.append(m_btn_unstage_all);
    append(m_staging_box);

    // 4. TreeView für Staged und Unstaged Changes
    m_tree_model = Gtk::TreeStore::create(m_columns);
    m_tree_view.set_model(m_tree_model);
    m_tree_view.set_headers_visible(true);
    m_tree_view.set_enable_search(false);
    m_tree_view.set_tooltip_text(_("Git-Änderungen: Doppelklick oder Enter zum Stagen/Unstagen, Rechtsklick für Optionen"));

    m_tree_view.signal_row_activated().connect(
        sigc::mem_fun(*this, &GitPanel::on_row_activated)
    );

    m_tree_view.get_selection()->signal_changed().connect(
        sigc::mem_fun(*this, &GitPanel::on_tree_selection_changed)
    );

    auto gesture_click = Gtk::GestureClick::create();
    gesture_click->set_button(3); // Rechtsklick
    gesture_click->signal_pressed().connect(sigc::mem_fun(*this, &GitPanel::on_right_click));
    m_tree_view.add_controller(gesture_click);

    m_tree_scrolled.set_child(m_tree_view);
    m_tree_scrolled.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    m_tree_scrolled.set_vexpand(true);
    m_tree_scrolled.set_hexpand(true);
    append(m_tree_scrolled);

    // 5. Commit-Bereich inklusive KI-Message Generator
    m_commit_box.set_margin_top(4);

    m_lbl_commit.set_text(_("Commit-Nachricht:"));
    m_lbl_commit.set_hexpand(true);
    m_btn_ai_msg.set_label(_("✨ KI-Nachricht"));
    m_btn_ai_msg.set_tooltip_text(_("KI-Commit-Message aus Diff generieren (Strg+Alt+M)"));
    m_btn_ai_msg.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::generate_ai_commit_message));

    m_commit_title_box.append(m_lbl_commit);
    m_commit_title_box.append(m_btn_ai_msg);
    m_commit_box.append(m_commit_title_box);

    m_txt_commit_message.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
    m_txt_commit_message.set_left_margin(6);
    m_txt_commit_message.set_right_margin(6);
    m_txt_commit_message.set_top_margin(6);
    m_txt_commit_message.set_bottom_margin(6);
    m_txt_commit_message.set_tooltip_text(_("Commit-Nachricht eingeben (Strg+Enter zum Ausführen des Commits)"));
    m_txt_commit_message.get_buffer()->signal_changed().connect(
        sigc::mem_fun(*this, &GitPanel::update_commit_sensitivity)
    );

    auto key_ctrl = Gtk::EventControllerKey::create();
    key_ctrl->signal_key_pressed().connect([this](guint keyval, guint, Gdk::ModifierType state) {
        bool ctrl = (static_cast<unsigned int>(state & Gdk::ModifierType::CONTROL_MASK) != 0);
        if (ctrl && (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter)) {
            on_commit_clicked();
            return true;
        }
        return false;
    }, false);
    m_txt_commit_message.add_controller(key_ctrl);

    m_msg_scrolled.set_child(m_txt_commit_message);
    m_msg_scrolled.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    m_msg_scrolled.set_size_request(-1, 65);
    m_msg_scrolled.set_has_frame(true);
    m_msg_scrolled.add_css_class("commit-message-frame");

    auto css_provider = Gtk::CssProvider::create();
    css_provider->load_from_data(
        ".commit-message-frame {\n"
        "  border: 1px solid alpha(currentColor, 0.25);\n"
        "  border-radius: 6px;\n"
        "}\n"
        ".commit-message-frame:focus-within {\n"
        "  border: 1px solid #3584e4;\n"
        "}\n"
    );
    m_msg_scrolled.get_style_context()->add_provider(css_provider, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    m_commit_box.append(m_msg_scrolled);

    m_btn_commit.set_label(_("✓ Commit"));
    m_btn_commit.add_css_class("suggested-action");
    m_btn_commit.set_sensitive(false);
    m_btn_commit.set_tooltip_text(_("Commit mit gestagten Änderungen erstellen (Strg+Enter)"));
    m_btn_commit.signal_clicked().connect(sigc::mem_fun(*this, &GitPanel::on_commit_clicked));

    m_lbl_status.set_hexpand(true);
    m_lbl_status.set_halign(Gtk::Align::START);
    m_lbl_status.set_ellipsize(Pango::EllipsizeMode::END);

    m_commit_action_box.append(m_btn_commit);
    m_commit_action_box.append(m_lbl_status);
    m_commit_box.append(m_commit_action_box);

    append(m_commit_box);

    m_popover_menu = Gtk::manage(new Gtk::PopoverMenu());
    m_popover_menu->set_parent(m_tree_view);
}

std::string GitPanel::get_ini_path() const {
    std::string repo_path = m_git_controller.getRepoPath();
    if (!repo_path.empty()) {
        std::filesystem::path p = std::filesystem::path(repo_path) / "projekt.ini";
        if (std::filesystem::exists(p)) {
            return p.string();
        }
    }
    if (std::filesystem::exists("projekt.ini")) {
        return "projekt.ini";
    }
    return ConfigManager::getConfigFile().string();
}

void GitPanel::save_column_order_to_ini() {
    if (m_is_loading_columns) return;

    std::string ini_path = get_ini_path();

    auto cols = m_tree_view.get_columns();
    std::vector<int> order;
    for (auto* col : cols) {
        if (col == m_col_file) order.push_back(0);
        else if (col == m_col_status) order.push_back(1);
    }

    if (order.empty()) return;

    int w0 = m_col_file ? (m_col_file->get_width() > 10 ? m_col_file->get_width() : m_col_file->get_fixed_width()) : 180;
    int w1 = m_col_status ? (m_col_status->get_width() > 10 ? m_col_status->get_width() : m_col_status->get_fixed_width()) : 55;

    if (w0 <= 10 && w1 <= 10) return;

    if (order == s_last_order && w0 == s_last_width_file && w1 == s_last_width_status) {
        return;
    }

    std::vector<int> widths = {w0, w1};

    try {
        auto keyfile = Glib::KeyFile::create();
        if (std::filesystem::exists(ini_path)) {
            keyfile->load_from_file(ini_path, Glib::KeyFile::Flags::KEEP_COMMENTS | Glib::KeyFile::Flags::KEEP_TRANSLATIONS);
        }
        keyfile->set_integer_list("GitPanel", "column_order", order);
        keyfile->set_integer_list("GitPanel", "column_widths", widths);
        keyfile->save_to_file(ini_path);

        s_last_order = order;
        s_last_width_file = w0;
        s_last_width_status = w1;
    } catch (const Glib::Error& e) {
        std::cerr << "[!] GLib-Fehler beim Speichern der GitPanel-Spalten in " << ini_path << ": " << e.what() << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "[!] Fehler beim Speichern der GitPanel-Spalten in " << ini_path << ": " << e.what() << std::endl;
    }
}

void GitPanel::load_column_order_from_ini() {
    std::string ini_path = get_ini_path();
    if (!std::filesystem::exists(ini_path)) return;

    try {
        auto keyfile = Glib::KeyFile::create();
        keyfile->load_from_file(ini_path);
        if (!keyfile->has_group("GitPanel")) {
            return;
        }

        m_is_loading_columns = true;

        if (keyfile->has_key("GitPanel", "column_widths")) {
            std::vector<int> widths = keyfile->get_integer_list("GitPanel", "column_widths");
            if (widths.size() >= 2) {
                if (m_col_file && widths[0] > 10) m_col_file->set_fixed_width(widths[0]);
                if (m_col_status && widths[1] > 10) m_col_status->set_fixed_width(widths[1]);
            }
        }

        if (keyfile->has_key("GitPanel", "column_order")) {
            std::vector<int> order = keyfile->get_integer_list("GitPanel", "column_order");
            Gtk::TreeViewColumn* prev_col = nullptr;
            for (int id : order) {
                Gtk::TreeViewColumn* target_col = nullptr;
                if (id == 0) target_col = m_col_file;
                else if (id == 1) target_col = m_col_status;

                if (target_col) {
                    if (!prev_col) {
                        m_tree_view.move_column_to_start(*target_col);
                    } else {
                        m_tree_view.move_column_after(*target_col, *prev_col);
                    }
                    prev_col = target_col;
                }
            }
        }

        auto cols = m_tree_view.get_columns();
        s_last_order.clear();
        for (auto* col : cols) {
            if (col == m_col_file) s_last_order.push_back(0);
            else if (col == m_col_status) s_last_order.push_back(1);
        }
        s_last_width_file = m_col_file ? m_col_file->get_fixed_width() : 180;
        s_last_width_status = m_col_status ? m_col_status->get_fixed_width() : 55;

        m_is_loading_columns = false;
    } catch (const Glib::Error& e) {
        m_is_loading_columns = false;
        std::cerr << "[!] GLib-Fehler beim Laden der GitPanel-Spalten aus " << ini_path << ": " << e.what() << std::endl;
    } catch (const std::exception& e) {
        m_is_loading_columns = false;
        std::cerr << "[!] Fehler beim Laden der GitPanel-Spalten aus " << ini_path << ": " << e.what() << std::endl;
    }
}

void GitPanel::setup_tree_columns() {
    auto renderer_name = Gtk::manage(new Gtk::CellRendererText());
    renderer_name->property_ellipsize() = Pango::EllipsizeMode::END;
    int col_file_idx = m_tree_view.append_column(_("Änderungen"), *renderer_name);
    m_col_file = m_tree_view.get_column(col_file_idx - 1);
    if (m_col_file) {
        m_col_file->set_sizing(Gtk::TreeViewColumn::Sizing::FIXED);
        m_col_file->set_reorderable(true);
        m_col_file->set_resizable(true);
        m_col_file->set_min_width(50);
        m_col_file->set_fixed_width(180);
        m_col_file->pack_start(*renderer_name, true);
        m_col_file->set_cell_data_func(*renderer_name, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto row = *iter;
            bool is_group = row[m_columns.m_col_is_group];
            Glib::ustring name = row[m_columns.m_col_display_name];
            Glib::ustring badge = row[m_columns.m_col_badge];

            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (!text_renderer) return;

            if (is_group) {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#4A90E2";
                text_renderer->property_text() = name + " (" + badge + ")";
            } else {
                text_renderer->property_weight() = PANGO_WEIGHT_NORMAL;
                text_renderer->property_foreground() = "";
                text_renderer->property_text() = name;
            }
        });

        m_col_file->property_width().signal_changed().connect([this]() {
            if (!m_is_loading_columns) {
                int w = m_col_file->get_width();
                if (w > 10) m_col_file->set_fixed_width(w);
                save_column_order_to_ini();
            }
        });
    }

    auto renderer_status = Gtk::manage(new Gtk::CellRendererText());
    renderer_status->property_alignment() = Pango::Alignment::CENTER;
    int col_status_idx = m_tree_view.append_column(_("Status"), *renderer_status);
    m_col_status = m_tree_view.get_column(col_status_idx - 1);
    if (m_col_status) {
        m_col_status->set_sizing(Gtk::TreeViewColumn::Sizing::FIXED);
        m_col_status->set_reorderable(true);
        m_col_status->set_resizable(true);
        m_col_status->set_min_width(35);
        m_col_status->set_fixed_width(55);
        m_col_status->pack_start(*renderer_status, false);
        m_col_status->set_cell_data_func(*renderer_status, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto row = *iter;
            bool is_group = row[m_columns.m_col_is_group];
            Glib::ustring code = row[m_columns.m_col_status_code];

            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (!text_renderer) return;

            if (is_group) {
                text_renderer->property_text() = "";
                return;
            }

            text_renderer->property_text() = code;
            if (code == "M" || code == "R") {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#E5A50A";
            } else if (code == "A") {
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
                text_renderer->property_foreground() = "#2ECC71";
            } else if (code == "?" || code == "??") {
                text_renderer->property_weight() = PANGO_WEIGHT_NORMAL;
                text_renderer->property_foreground() = "#1ABC9C";
            } else if (code == "D") {
                text_renderer->property_weight() = PANGO_WEIGHT_NORMAL;
                text_renderer->property_foreground() = "#E74C3C";
            } else {
                text_renderer->property_weight() = PANGO_WEIGHT_NORMAL;
                text_renderer->property_foreground() = "#8E8E8E";
            }
        });

        m_col_status->property_width().signal_changed().connect([this]() {
            if (!m_is_loading_columns) {
                int w = m_col_status->get_width();
                if (w > 10) m_col_status->set_fixed_width(w);
                save_column_order_to_ini();
            }
        });
    }

    m_tree_view.signal_columns_changed().connect([this]() {
        if (!m_is_loading_columns) {
            save_column_order_to_ini();
        }
    });
}

void GitPanel::setup_context_menu() {
    m_action_group = Gio::SimpleActionGroup::create();

    m_action_group->add_action("stage", [this]() {
        if (!m_context_target_path.empty()) {
            if (m_git_controller.stageFile(m_context_target_path)) {
                refresh();
                m_signal_git_changed.emit();
            }
        }
    });

    m_action_group->add_action("unstage", [this]() {
        if (!m_context_target_path.empty()) {
            if (m_git_controller.unstageFile(m_context_target_path)) {
                refresh();
                m_signal_git_changed.emit();
            }
        }
    });

    m_action_group->add_action("discard", [this]() {
        if (m_context_target_path.empty()) return;

        auto dialog = Gtk::AlertDialog::create(_("Änderungen verwerfen"));
        dialog->set_message(_("Möchtest du alle lokalen Änderungen unwiderruflich verwerfen?"));
        dialog->set_buttons({_("Abbrechen"), _("Verwerfen")});
        dialog->set_cancel_button(0);
        dialog->set_default_button(1);

        Gtk::Window* parent = dynamic_cast<Gtk::Window*>(get_root());
        if (parent) {
            dialog->choose(*parent, [this, dialog](const Glib::RefPtr<Gio::AsyncResult>& result) {
                try {
                    int resp = dialog->choose_finish(result);
                    if (resp == 1) {
                        if (m_git_controller.discardChanges(m_context_target_path)) {
                            refresh();
                            m_signal_git_changed.emit();
                        }
                    }
                } catch (...) {}
            });
        }
    });

    m_action_group->add_action("open", [this]() {
        if (!m_context_target_path.empty()) {
            m_signal_file_selected.emit(m_context_target_path, m_context_target_is_staged);
        }
    });

    if (m_popover_menu) {
        m_popover_menu->insert_action_group("gitpanel", m_action_group);
    }
}

void GitPanel::set_repo_path(const std::string& repoPath) {
    m_git_controller.setRepoPath(repoPath);
    m_is_loading_columns = true;
    load_column_order_from_ini();
    m_is_loading_columns = false;
    refresh();
}

void GitPanel::init_repo() {
    if (m_git_controller.initRepo()) {
        core::LogManager::getInstance().logInfo(_("Git-Repository erfolgreich initialisiert in: ") + m_git_controller.getRepoPath());
        refresh();
        m_signal_git_changed.emit();
    } else {
        core::LogManager::getInstance().logError(_("Initialisierung des Git-Repositories fehlgeschlagen."));
        m_lbl_status.set_text(_("Fehler bei 'git init'!"));
    }
}

void GitPanel::stage_all() {
    on_stage_all_clicked();
}

void GitPanel::unstage_all() {
    on_unstage_all_clicked();
}

void GitPanel::commit() {
    on_commit_clicked();
}

void GitPanel::push() {
    on_push_clicked();
}

void GitPanel::pull() {
    on_pull_clicked();
}

void GitPanel::fetch() {
    on_fetch_clicked();
}

void GitPanel::open_merge_dialog() {
    on_merge_clicked();
}

void GitPanel::generate_ai_commit_message() {
    if (!m_git_controller.isGitRepo()) {
        m_lbl_status.set_text(_("Kein Git-Repository."));
        return;
    }

    std::string diff = m_git_controller.getRawDiff("", true);
    if (diff.empty()) {
        diff = m_git_controller.getRawDiff("", false);
    }

    if (diff.empty()) {
        m_lbl_status.set_text(_("Keine Änderungen für KI-Vorschlag vorhanden."));
        return;
    }

    if (diff.size() > 12000) {
        diff = diff.substr(0, 12000) + _("\n... [Diff gekürzt]");
    }

    m_btn_ai_msg.set_sensitive(false);
    m_lbl_status.set_text(_("Generiere KI-Commit-Message..."));

    std::thread([this, diff]() {
        try {
            IniConfig config;
            config.load(ConfigManager::getConfigFile().string());

            const char* envKey = std::getenv("GEMINI_API_KEY");
            bool hasGeminiKey = (envKey && std::string(envKey).length() > 0);
            bool useLlama = !hasGeminiKey;

            std::string modelId = useLlama ? config.get("Llama", "ModelId", "llama3")
                                           : config.get("Gemini", "ModelId", "gemini-3.8-flash");
            std::string endpoint = config.get("Llama", "Endpoint", "http://localhost:11434/v1");
            long timeout = useLlama ? config.get("Llama", "Timeout Seconds", 60L)
                                    : config.get("Gemini", "Timeout Seconds", 60L);

            GeminiClient client(modelId, useLlama, endpoint, timeout);

            std::string systemPrompt =
                "Du bist ein erfahrener C++ Softwareentwickler und Git-Experte. "
                "Erstelle eine präzise, prägnante Git-Commit-Message nach dem Conventional Commits Standard "
                "(z. B. feat(...): ..., fix(...): ..., refactor(...): ..., docs(...): ...). "
                "Antworte AUSSCHLIESSLICH mit der einzeiligen oder maximal dreizeiligen Commit-Message ohne Anführungszeichen, "
                "ohne Markdown-Backticks und ohne jede weitere Erklärung.";

            std::string prompt = _("Erstelle die Commit-Message basierend auf diesem Diff:\n\n") + diff;
            std::string response = client.generateContent(prompt, systemPrompt);

            auto trim = [](std::string& s) {
                size_t first = s.find_first_not_of(" \t\r\n`'\"");
                if (first == std::string::npos) { s.clear(); return; }
                size_t last = s.find_last_not_of(" \t\r\n`'\"");
                s = s.substr(first, (last - first + 1));
            };
            trim(response);

            if (response.rfind("```", 0) == 0) {
                size_t nxt = response.find('\n');
                if (nxt != std::string::npos) response = response.substr(nxt + 1);
                if (response.size() >= 3 && response.substr(response.size() - 3) == "```") {
                    response = response.substr(0, response.size() - 3);
                }
                trim(response);
            }

            Glib::signal_idle().connect([this, response]() {
                m_txt_commit_message.get_buffer()->set_text(response);
                m_btn_ai_msg.set_sensitive(true);
                update_commit_sensitivity();
                m_lbl_status.set_text(_("✓ KI-Vorschlag eingefügt."));
                core::LogManager::getInstance().logInfo(_("KI-Commit-Message generiert: ") + response);
                return false;
            });
        } catch (const std::exception& e) {
            std::string err = e.what();
            Glib::signal_idle().connect([this, err]() {
                m_btn_ai_msg.set_sensitive(true);
                m_lbl_status.set_text(_("Fehler bei KI-Generierung."));
                core::LogManager::getInstance().logWarning(_("KI-Commit-Message Fehler: ") + err);
                return false;
            });
        }
    }).detach();
}

void GitPanel::set_remote_buttons_sensitive(bool sensitive) {
    m_btn_fetch.set_sensitive(sensitive);
    m_btn_pull.set_sensitive(sensitive);
    m_btn_push.set_sensitive(sensitive);
}

void GitPanel::refresh() {
    m_tree_model->clear();
    m_staged_count = 0;
    m_unstaged_count = 0;

    if (!m_git_controller.isGitRepo()) {
        m_no_repo_box.set_visible(true);
        m_branch_box.set_visible(false);
        m_remote_box.set_visible(false);
        m_staging_box.set_visible(false);
        m_tree_scrolled.set_visible(false);
        m_commit_box.set_visible(false);

        m_is_updating_branch_dropdown = true;
        m_branch_list = Gtk::StringList::create({_("Kein Git-Repository")});
        m_branch_dropdown.set_model(m_branch_list);
        m_branch_dropdown.set_sensitive(false);
        m_is_updating_branch_dropdown = false;

        m_btn_new_branch.set_sensitive(false);
        m_btn_merge.set_sensitive(false);
        set_remote_buttons_sensitive(false);
        m_lbl_sync_info.set_text("");
        m_btn_stage_all.set_sensitive(false);
        m_btn_unstage_all.set_sensitive(false);
        m_btn_commit.set_sensitive(false);
        m_btn_ai_msg.set_sensitive(false);
        m_lbl_status.set_text(_("Verzeichnis nicht unter Versionskontrolle."));
        return;
    }

    m_no_repo_box.set_visible(false);
    m_branch_box.set_visible(true);
    m_remote_box.set_visible(true);
    m_staging_box.set_visible(true);
    m_tree_scrolled.set_visible(true);
    m_commit_box.set_visible(true);

    m_branch_dropdown.set_sensitive(true);
    m_btn_new_branch.set_sensitive(true);
    m_btn_merge.set_sensitive(true);
    m_btn_ai_msg.set_sensitive(true);
    set_remote_buttons_sensitive(true);

    core::GitStatus status = m_git_controller.getStatus();
    m_current_branch_name = status.current_branch.empty() ? "HEAD" : status.current_branch;

    // 1. Branches in Dropdown einpflegen
    auto allBranches = m_git_controller.getBranches();
    std::vector<Glib::ustring> localBranchNames;
    guint selectedIdx = 0;
    guint idx = 0;

    for (const auto& b : allBranches) {
        if (!b.is_remote) {
            localBranchNames.push_back(b.name);
            if (b.is_current) {
                selectedIdx = idx;
            }
            idx++;
        }
    }

    if (localBranchNames.empty()) {
        localBranchNames.push_back(m_current_branch_name);
        selectedIdx = 0;
    }

    m_is_updating_branch_dropdown = true;
    m_branch_list = Gtk::StringList::create(localBranchNames);
    m_branch_dropdown.set_model(m_branch_list);
    m_branch_dropdown.set_selected(selectedIdx);
    m_is_updating_branch_dropdown = false;

    // 2. Sync-Status anzeigen
    if (status.ahead > 0 || status.behind > 0) {
        std::string sync_text = "";
        if (status.ahead > 0) sync_text += "↑" + std::to_string(status.ahead);
        if (status.behind > 0) {
            if (!sync_text.empty()) sync_text += " ";
            sync_text += "↓" + std::to_string(status.behind);
        }
        m_lbl_sync_info.set_text(sync_text);
        m_lbl_sync_info.set_tooltip_text(_("Commits: ") + std::to_string(status.ahead) + _(" voraus, ") +
                                         std::to_string(status.behind) + _(" hinterher"));
    } else if (!status.upstream_branch.empty()) {
        m_lbl_sync_info.set_text(_("✓ Sync"));
        m_lbl_sync_info.set_tooltip_text(_("Branch ist synchron mit ") + status.upstream_branch);
    } else {
        m_lbl_sync_info.set_text(_("Lokal"));
        m_lbl_sync_info.set_tooltip_text(_("Kein Upstream-Tracking eingerichtet."));
    }

    // 3. Staging-Baum aufbauen
    auto staged_group_iter = m_tree_model->append();
    (*staged_group_iter)[m_columns.m_col_display_name] = _("Bereitgestellte Änderungen");
    (*staged_group_iter)[m_columns.m_col_path] = "";
    (*staged_group_iter)[m_columns.m_col_status_code] = "";
    (*staged_group_iter)[m_columns.m_col_is_group] = true;
    (*staged_group_iter)[m_columns.m_col_is_staged] = true;

    auto unstaged_group_iter = m_tree_model->append();
    (*unstaged_group_iter)[m_columns.m_col_display_name] = _("Änderungen");
    (*unstaged_group_iter)[m_columns.m_col_path] = "";
    (*unstaged_group_iter)[m_columns.m_col_status_code] = "";
    (*unstaged_group_iter)[m_columns.m_col_is_group] = true;
    (*unstaged_group_iter)[m_columns.m_col_is_staged] = false;

    for (const auto& f : status.files) {
        if (f.staged) {
            auto child = m_tree_model->append(staged_group_iter->children());
            (*child)[m_columns.m_col_display_name] = f.path;
            (*child)[m_columns.m_col_path] = f.path;
            (*child)[m_columns.m_col_status_code] = core::GitParser::statusToShortCode(f.index_status);
            (*child)[m_columns.m_col_is_group] = false;
            (*child)[m_columns.m_col_is_staged] = true;
            m_staged_count++;
        }

        if (f.unstaged || f.status == core::GitFileStatus::Untracked) {
            auto child = m_tree_model->append(unstaged_group_iter->children());
            (*child)[m_columns.m_col_display_name] = f.path;
            (*child)[m_columns.m_col_path] = f.path;
            auto sc = (f.status == core::GitFileStatus::Untracked) ? "?" : core::GitParser::statusToShortCode(f.worktree_status);
            (*child)[m_columns.m_col_status_code] = sc;
            (*child)[m_columns.m_col_is_group] = false;
            (*child)[m_columns.m_col_is_staged] = false;
            m_unstaged_count++;
        }
    }

    (*staged_group_iter)[m_columns.m_col_badge] = std::to_string(m_staged_count);
    (*unstaged_group_iter)[m_columns.m_col_badge] = std::to_string(m_unstaged_count);

    m_tree_view.expand_all();

    m_btn_stage_all.set_sensitive(m_unstaged_count > 0);
    m_btn_unstage_all.set_sensitive(m_staged_count > 0);

    update_commit_sensitivity();

    if (m_staged_count == 0 && m_unstaged_count == 0) {
        m_lbl_status.set_text(_("Keine Änderungen (sauber)."));
    } else {
        m_lbl_status.set_text(std::to_string(m_staged_count) + " " + _("bereitgestellt") + ", " +
                              std::to_string(m_unstaged_count) + " " + _("ungestaged."));
    }
}

void GitPanel::on_branch_selected() {
    if (m_is_updating_branch_dropdown) return;

    Glib::signal_idle().connect_once([this]() {
        if (m_is_updating_branch_dropdown) return;

        guint selected = m_branch_dropdown.get_selected();
        if (!m_branch_list || selected >= m_branch_list->get_n_items()) return;

        Glib::ustring chosen_branch = m_branch_list->get_string(selected);
        if (chosen_branch.empty() || chosen_branch.raw() == m_current_branch_name) {
            return;
        }

        std::string target = chosen_branch.raw();

        if (m_git_controller.checkoutBranch(target)) {
            core::LogManager::getInstance().logInfo(_("Auf Git-Branch gewechselt: ") + target);
            m_lbl_status.set_text(_("Branch: ") + target);
            refresh();
            m_signal_git_changed.emit();
        } else {
            core::LogManager::getInstance().logError(_("Fehler beim Wechseln auf Branch '") + target + _("'. Möglicherweise ungespeicherte Konflikte vorhanden."));
            m_lbl_status.set_text(_("Fehler beim Branch-Wechsel!"));
            refresh();
        }
    });
}

void GitPanel::on_new_branch_clicked() {
    auto dialog = new Gtk::Window();
    dialog->set_title(_("Neuen Git-Branch erstellen"));
    dialog->set_default_size(360, 150);
    dialog->set_modal(true);

    if (auto parent_win = dynamic_cast<Gtk::Window*>(get_root())) {
        dialog->set_transient_for(*parent_win);
    }

    auto box = Gtk::manage(new Gtk::Box(Gtk::Orientation::VERTICAL, 10));
    box->set_margin(14);
    dialog->set_child(*box);

    auto lbl = Gtk::manage(new Gtk::Label(_("Name des neuen Branches:"), Gtk::Align::START));
    box->append(*lbl);

    auto entry = Gtk::manage(new Gtk::Entry());
    entry->set_placeholder_text(_("z. B. feature/ui-sync"));
    entry->set_tooltip_text(_("Name des neuen Arbeits-Branches eingeben"));
    entry->set_activates_default(true);
    box->append(*entry);

    auto chk_checkout = Gtk::manage(new Gtk::CheckButton(_("Direkt auf neuen Branch wechseln")));
    chk_checkout->set_tooltip_text(_("Nach der Erstellung sofort auf den neuen Branch wechseln"));
    chk_checkout->set_active(true);
    box->append(*chk_checkout);

    auto btn_box = Gtk::manage(new Gtk::Box(Gtk::Orientation::HORIZONTAL, 8));
    btn_box->set_halign(Gtk::Align::END);

    auto btn_cancel = Gtk::manage(new Gtk::Button(_("Abbrechen")));
    btn_cancel->set_tooltip_text(_("Branch-Erstellung abbrechen"));
    auto btn_ok = Gtk::manage(new Gtk::Button(_("Erstellen")));
    btn_ok->set_tooltip_text(_("Neuen Branch erstellen"));
    btn_ok->add_css_class("suggested-action");

    btn_cancel->signal_clicked().connect([dialog]() {
        dialog->close();
        delete dialog;
    });

    auto do_create = [this, dialog, entry, chk_checkout]() {
        std::string name = entry->get_text();
        size_t first = name.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return;
        size_t last = name.find_last_not_of(" \t\r\n");
        name = name.substr(first, last - first + 1);

        if (!name.empty()) {
            bool checkout = chk_checkout->get_active();
            if (m_git_controller.createBranch(name, checkout)) {
                core::LogManager::getInstance().logInfo(
                    _("Branch '") + name + _("' erfolgreich erstellt") + (checkout ? _(" und ausgecheckt.") : ".")
                );
                Glib::signal_idle().connect_once([this]() {
                    refresh();
                    m_signal_git_changed.emit();
                });
            } else {
                core::LogManager::getInstance().logError(_("Fehler beim Erstellen des Branches '") + name + _("'."));
            }
        }
        dialog->close();
        delete dialog;
    };

    btn_ok->signal_clicked().connect(do_create);
    entry->signal_activate().connect(do_create);

    btn_box->append(*btn_cancel);
    btn_box->append(*btn_ok);
    box->append(*btn_box);

    dialog->present();
}

void GitPanel::on_merge_clicked() {
    if (!m_git_controller.isGitRepo()) {
        m_lbl_status.set_text(_("Kein Git-Repository."));
        return;
    }

    auto allBranches = m_git_controller.getBranches();
    std::vector<std::string> localBranches;
    for (const auto& b : allBranches) {
        if (!b.is_remote) {
            localBranches.push_back(b.name);
        }
    }

    if (localBranches.empty()) {
        localBranches.push_back(m_current_branch_name.empty() ? "main" : m_current_branch_name);
    }

    Gtk::Window* parent = dynamic_cast<Gtk::Window*>(get_root());
    if (!parent) return;

    auto dialog = new gui::dialogs::MergeBranchDialog(
        *parent,
        localBranches,
        m_current_branch_name,
        [this](const std::string& sourceBranch, const std::string& targetBranch) {
            set_remote_buttons_sensitive(false);
            m_lbl_status.set_text(_("Führe Git Merge aus..."));

            std::thread([this, sourceBranch, targetBranch]() {
                std::string out;
                bool ok = m_git_controller.mergeBranches(sourceBranch, targetBranch, &out);
                Glib::signal_idle().connect([this, ok, sourceBranch, targetBranch, out]() {
                    set_remote_buttons_sensitive(true);
                    if (ok) {
                        core::LogManager::getInstance().logInfo(
                            _("Git Merge von '") + sourceBranch + _("' in '") + targetBranch + _("' erfolgreich:\n") + out
                        );
                        m_lbl_status.set_text(_("✓ Merge erfolgreich."));
                    } else {
                        core::LogManager::getInstance().logWarning(
                            _("Git Merge von '") + sourceBranch + _("' in '") + targetBranch + _("' fehlgeschlagen:\n") + out
                        );
                        m_lbl_status.set_text(_("Fehler bei Merge!"));
                    }
                    refresh();
                    m_signal_git_changed.emit();
                    return false;
                });
            }).detach();
        }
    );

    dialog->signal_close_request().connect([dialog]() {
        delete dialog;
        return false;
    }, false);
    dialog->present();
}

void GitPanel::on_fetch_clicked() {
    set_remote_buttons_sensitive(false);
    m_lbl_status.set_text(_("Führe 'git fetch' aus..."));

    std::thread([this]() {
        std::string out;
        bool ok = m_git_controller.fetch(&out);
        Glib::signal_idle().connect([this, ok, out]() {
            set_remote_buttons_sensitive(true);
            if (ok) {
                core::LogManager::getInstance().logInfo(_("Git Fetch erfolgreich ausgeführt.\n") + out);
                m_lbl_status.set_text(_("✓ Fetch erfolgreich."));
            } else {
                core::LogManager::getInstance().logWarning(_("Git Fetch fehlgeschlagen:\n") + out);
                m_lbl_status.set_text(_("Fehler bei Fetch."));
            }
            refresh();
            m_signal_git_changed.emit();
            return false;
        });
    }).detach();
}

void GitPanel::on_pull_clicked() {
    set_remote_buttons_sensitive(false);
    m_lbl_status.set_text(_("Führe 'git pull' aus..."));

    std::thread([this]() {
        std::string out;
        bool ok = m_git_controller.pull(&out);
        Glib::signal_idle().connect([this, ok, out]() {
            set_remote_buttons_sensitive(true);
            if (ok) {
                core::LogManager::getInstance().logInfo(_("Git Pull erfolgreich ausgeführt.\n") + out);
                m_lbl_status.set_text(_("✓ Pull erfolgreich."));
            } else {
                core::LogManager::getInstance().logWarning(_("Git Pull fehlgeschlagen:\n") + out);
                m_lbl_status.set_text(_("Fehler bei Pull."));
            }
            refresh();
            m_signal_git_changed.emit();
            return false;
        });
    }).detach();
}

void GitPanel::on_push_clicked() {
    set_remote_buttons_sensitive(false);
    m_lbl_status.set_text(_("Führe 'git push' aus..."));

    std::thread([this]() {
        std::string out;
        bool ok = m_git_controller.push(&out);
        Glib::signal_idle().connect([this, ok, out]() {
            set_remote_buttons_sensitive(true);
            if (ok) {
                core::LogManager::getInstance().logInfo(_("Git Push erfolgreich ausgeführt.\n") + out);
                m_lbl_status.set_text(_("✓ Push erfolgreich."));
            } else {
                core::LogManager::getInstance().logWarning(_("Git Push fehlgeschlagen:\n") + out);
                m_lbl_status.set_text(_("Fehler bei Push."));
            }
            refresh();
            m_signal_git_changed.emit();
            return false;
        });
    }).detach();
}

void GitPanel::on_row_activated(const Gtk::TreeModel::Path& path, Gtk::TreeViewColumn*) {
    auto iter = m_tree_model->get_iter(path);
    if (!iter) return;

    auto row = *iter;
    bool is_group = row[m_columns.m_col_is_group];
    if (is_group) {
        if (m_tree_view.row_expanded(path)) {
            m_tree_view.collapse_row(path);
        } else {
            m_tree_view.expand_row(path, false);
        }
        return;
    }

    Glib::ustring file_path_ustr = row[m_columns.m_col_path];
    std::string file_path = file_path_ustr.raw();
    bool is_staged = row[m_columns.m_col_is_staged];

    if (is_staged) {
        if (m_git_controller.unstageFile(file_path)) {
            refresh();
            m_signal_git_changed.emit();
        }
    } else {
        if (m_git_controller.stageFile(file_path)) {
            refresh();
            m_signal_git_changed.emit();
        }
    }
}

void GitPanel::on_tree_selection_changed() {
    auto selection = m_tree_view.get_selection();
    if (!selection) return;

    auto iter = selection->get_selected();
    if (!iter) return;

    auto row = *iter;
    bool is_group = row[m_columns.m_col_is_group];
    if (!is_group) {
        Glib::ustring p_ustr = row[m_columns.m_col_path];
        bool staged = row[m_columns.m_col_is_staged];
        m_signal_file_selected.emit(p_ustr.raw(), staged);
    }
}

void GitPanel::on_right_click(int, double x, double y) {
    int bin_x = 0, bin_y = 0;
    m_tree_view.convert_widget_to_bin_window_coords(static_cast<int>(x), static_cast<int>(y), bin_x, bin_y);

    Gtk::TreeModel::Path tree_path;
    Gtk::TreeViewColumn* column = nullptr;
    int cell_x = 0, cell_y = 0;
    bool hit_row = m_tree_view.get_path_at_pos(bin_x, bin_y, tree_path, column, cell_x, cell_y);

    if (!hit_row) return;

    auto iter = m_tree_model->get_iter(tree_path);
    if (!iter) return;

    auto row = *iter;
    bool is_group = row[m_columns.m_col_is_group];
    if (is_group) return;

    m_tree_view.get_selection()->select(tree_path);

    Glib::ustring p_ustr = row[m_columns.m_col_path];
    m_context_target_path = p_ustr.raw();
    m_context_target_is_staged = row[m_columns.m_col_is_staged];

    auto menu = Gio::Menu::create();
    menu->append(_("Datei öffnen"), "gitpanel.open");

    if (m_context_target_is_staged) {
        menu->append(_("Aus Staging entfernen (Unstage)"), "gitpanel.unstage");
    } else {
        menu->append(_("Änderungen stagen (+)"), "gitpanel.stage");
        menu->append(_("Änderungen verwerfen"), "gitpanel.discard");
    }

    if (m_popover_menu) {
        m_popover_menu->set_menu_model(menu);

        Gdk::Rectangle rect;
        rect.set_x(static_cast<int>(x));
        rect.set_y(static_cast<int>(y) + 12);
        rect.set_width(1);
        rect.set_height(1);
        m_popover_menu->set_pointing_to(rect);
        m_popover_menu->popup();
    }
}

void GitPanel::on_stage_all_clicked() {
    if (m_git_controller.stageAll()) {
        refresh();
        m_signal_git_changed.emit();
    }
}

void GitPanel::on_unstage_all_clicked() {
    if (m_git_controller.unstageAll()) {
        refresh();
        m_signal_git_changed.emit();
    }
}

void GitPanel::update_commit_sensitivity() {
    auto buf = m_txt_commit_message.get_buffer();
    std::string text = buf ? buf->get_text() : "";

    auto trim = [](std::string& s) {
        size_t first = s.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) { s.clear(); return; }
        size_t last = s.find_last_not_of(" \t\r\n");
        s = s.substr(first, (last - first + 1));
    };
    trim(text);

    bool can_commit = (m_staged_count > 0 && !text.empty());
    m_btn_commit.set_sensitive(can_commit);
}

void GitPanel::on_commit_clicked() {
    auto buf = m_txt_commit_message.get_buffer();
    if (!buf) return;

    std::string msg = buf->get_text();
    auto trim = [](std::string& s) {
        size_t first = s.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) { s.clear(); return; }
        size_t last = s.find_last_not_of(" \t\r\n");
        s = s.substr(first, (last - first + 1));
    };
    trim(msg);

    if (msg.empty()) {
        m_lbl_status.set_text(_("Fehler: Bitte eine Commit-Nachricht eingeben."));
        return;
    }

    if (m_staged_count == 0) {
        m_lbl_status.set_text(_("Fehler: Keine Änderungen im Staging-Bereich."));
        return;
    }

    if (m_git_controller.commit(msg)) {
        buf->set_text("");
        m_lbl_status.set_text(_("✓ Commit erfolgreich erstellt!"));
        refresh();
        m_signal_git_changed.emit();

        Glib::signal_timeout().connect_once([this]() {
            if (m_staged_count == 0 && m_unstaged_count == 0) {
                m_lbl_status.set_text(_("Keine Änderungen (sauber)."));
            }
        }, 3500);
    } else {
        m_lbl_status.set_text(_("Fehler beim Erstellen des Commits."));
    }
}

} // namespace gui
