/**
 * @file GitPanel.hpp
 * @brief Deklaration der Klasse GitPanel für Staging, Commits, Branch-Verwaltung und Remote-Sync.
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

#include <gtkmm.h>
#include <string>
#include <vector>
#include <sigc++/sigc++.h>
#include "core/GitController.hpp"

namespace gui {

/**
 * @class GitPanel
 * @brief Interaktives GTK4-Panel zur Verwaltung von Staging, Unstaging, Commits, Branches und Remote-Synchronisation.
 */
class GitPanel : public Gtk::Box {
public:
    /**
     * @brief Konstruktor für das GitPanel.
     * @param repoPath Absoluter oder relativer Pfad zum Git-Repository.
     */
    explicit GitPanel(const std::string& repoPath = "");

    /**
     * @brief Standard-Destruktor.
     */
    ~GitPanel() override = default;

    /**
     * @brief Setzt das Arbeitsverzeichnis des Git-Repositories neu.
     * @param repoPath Verzeichnispfad des Projekts.
     */
    void set_repo_path(const std::string& repoPath);

    /**
     * @brief Aktualisiert die Statusanzeige, Branches, Dateilisten und Buttons.
     */
    void refresh();

    /**
     * @brief Initialisiert ein neues Git-Repository im Projektverzeichnis.
     */
    void init_repo();

    /**
     * @brief Staged alle Änderungen im gesamten Projekt.
     */
    void stage_all();

    /**
     * @brief Setzt alle gestagten Änderungen zurück.
     */
    void unstage_all();

    /**
     * @brief Generiert asynchron eine KI-Commit-Message basierend auf dem aktuellen Diff.
     */
    void generate_ai_commit_message();

    /**
     * @brief Führt den Commit mit der aktuellen Commit-Nachricht aus.
     */
    void commit();

    /**
     * @brief Sendet Commits an das Remote-Repository.
     */
    void push();

    /**
     * @brief Holt und integriert Änderungen vom Remote-Repository.
     */
    void pull();

    /**
     * @brief Aktualisiert Remote-Branches.
     */
    void fetch();

    /**
     * @brief Öffnet den Dialog zum Zusammenführen zweier Branches (Git Merge).
     */
    void open_merge_dialog();

    /**
     * @brief Liefert Zugriff auf den internen GitController.
     * @return Referenz auf core::GitController.
     */
    core::GitController& get_git_controller() { return m_git_controller; }

    /**
     * @brief Liefert Zugriff auf den internen GitController (const).
     * @return Konstante Referenz auf core::GitController.
     */
    const core::GitController& get_git_controller() const { return m_git_controller; }

    /**
     * @brief Signal, das ausgelöst wird, wenn der Benutzer eine Datei in der Liste anklickt.
     * @return Signal mit den Parametern: relativer Dateipfad (std::string) und staged-Flag (bool).
     */
    sigc::signal<void(const std::string&, bool)> signal_file_selected() {
        return m_signal_file_selected;
    }

    /**
     * @brief Signal, das ausgelöst wird, wenn eine Git-Modifikation durchgeführt wurde (Stage, Commit, Checkout etc.).
     * @return Parameterloses Signal-Objekt.
     */
    sigc::signal<void()> signal_git_changed() {
        return m_signal_git_changed;
    }

private:
    /**
     * @struct ModelColumns
     * @brief Spaltendefinition für das hierarchische Gtk::TreeStore-Datenmodell.
     */
    struct ModelColumns : public Gtk::TreeModel::ColumnRecord {
        ModelColumns() {
            add(m_col_display_name);
            add(m_col_path);
            add(m_col_status_code);
            add(m_col_is_group);
            add(m_col_is_staged);
            add(m_col_badge);
        }

        Gtk::TreeModelColumn<Glib::ustring> m_col_display_name; ///< Dateiname oder Gruppenbezeichnung
        Gtk::TreeModelColumn<Glib::ustring> m_col_path;         ///< Relativer Pfad der Datei
        Gtk::TreeModelColumn<Glib::ustring> m_col_status_code;  ///< Git Status-Kürzel (M, A, D, ?, R)
        Gtk::TreeModelColumn<bool> m_col_is_group;              ///< True für Hauptgruppenköpfe
        Gtk::TreeModelColumn<bool> m_col_is_staged;             ///< True für Staged-Einträge
        Gtk::TreeModelColumn<Glib::ustring> m_col_badge;        ///< Anzahlbadge für Gruppenköpfe
    };

    void setup_ui();
    void setup_tree_columns();
    void setup_context_menu();
    void on_row_activated(const Gtk::TreeModel::Path& path, Gtk::TreeViewColumn* column);
    void on_tree_selection_changed();
    void on_right_click(int n_press, double x, double y);

    void on_stage_all_clicked();
    void on_unstage_all_clicked();
    void on_commit_clicked();
    void update_commit_sensitivity();

    void on_branch_selected();
    void on_new_branch_clicked();
    void on_merge_clicked();
    void on_fetch_clicked();
    void on_pull_clicked();
    void on_push_clicked();
    void set_remote_buttons_sensitive(bool sensitive);

    std::string get_ini_path() const;
    void save_column_order_to_ini();
    void load_column_order_from_ini();

    core::GitController m_git_controller;
    ModelColumns m_columns;
    Glib::RefPtr<Gtk::TreeStore> m_tree_model;

    // UI-Elemente: Wenn kein Git-Repository vorhanden ist
    Gtk::Box m_no_repo_box{Gtk::Orientation::VERTICAL, 10};
    Gtk::Label m_lbl_no_repo{"Dieses Projekt ist noch kein Git-Repository."};
    Gtk::Button m_btn_init_repo{"Git-Repository initialisieren"};

    // UI-Elemente: Branch-Zeile
    Gtk::Box m_branch_box{Gtk::Orientation::HORIZONTAL, 4};
    Gtk::DropDown m_branch_dropdown;
    Glib::RefPtr<Gtk::StringList> m_branch_list;
    Gtk::Button m_btn_new_branch{"+"};
    Gtk::Button m_btn_merge{"🔀"};
    Gtk::Button m_btn_refresh{"🔄"};
    bool m_is_updating_branch_dropdown{false};
    std::string m_current_branch_name;

    // UI-Elemente: Remote-Sync-Zeile
    Gtk::Box m_remote_box{Gtk::Orientation::HORIZONTAL, 4};
    Gtk::Button m_btn_fetch{"Fetch"};
    Gtk::Button m_btn_pull{"⬇ Pull"};
    Gtk::Button m_btn_push{"⬆ Push"};
    Gtk::Label m_lbl_sync_info{""};

    // UI-Elemente: Staging-Zeile
    Gtk::Box m_staging_box{Gtk::Orientation::HORIZONTAL, 4};
    Gtk::Label m_lbl_staging_title{"Staging:", Gtk::Align::START};
    Gtk::Button m_btn_stage_all{"+ Alle"};
    Gtk::Button m_btn_unstage_all{"- Alle"};

    // UI-Elemente: Baumansicht
    Gtk::ScrolledWindow m_tree_scrolled;
    Gtk::TreeView m_tree_view;
    Gtk::TreeViewColumn* m_col_file{nullptr};
    Gtk::TreeViewColumn* m_col_status{nullptr};
    bool m_is_loading_columns{false};

    // UI-Elemente: Commit-Bereich
    Gtk::Box m_commit_box{Gtk::Orientation::VERTICAL, 4};
    Gtk::Box m_commit_title_box{Gtk::Orientation::HORIZONTAL, 6};
    Gtk::Label m_lbl_commit{"Commit-Nachricht:", Gtk::Align::START};
    Gtk::Button m_btn_ai_msg{"✨ KI-Nachricht"};
    Gtk::ScrolledWindow m_msg_scrolled;
    Gtk::TextView m_txt_commit_message;
    Gtk::Box m_commit_action_box{Gtk::Orientation::HORIZONTAL, 6};
    Gtk::Button m_btn_commit{"✓ Commit"};
    Gtk::Label m_lbl_status{""};

    // Kontextmenü
    Gtk::PopoverMenu* m_popover_menu{nullptr};
    Glib::RefPtr<Gio::SimpleActionGroup> m_action_group;
    std::string m_context_target_path;
    bool m_context_target_is_staged{false};

    sigc::signal<void(const std::string&, bool)> m_signal_file_selected;
    sigc::signal<void()> m_signal_git_changed;

    size_t m_staged_count{0};
    size_t m_unstaged_count{0};
};

} // namespace gui
