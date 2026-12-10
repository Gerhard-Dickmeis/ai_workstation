#pragma once

#include <gtkmm/window.h>
#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/treeview.h>
#include <gtkmm/treestore.h>
#include <gtkmm/button.h>
#include <string>
#include <vector>
#include <functional>

/**
 * @file UndoDialog.hpp
 * @brief Deklaration des Dialogfensters zur Auswahl von Rollback-Checkpoints und Ausführung von Undo.
 * @author Gerhard Dickmeis
 * @date 2026-03-30
 */

namespace gui::dialogs {

/**
 * @struct UndoCheckpointInfo
 * @brief Enthält Metadaten eines gesicherten Projekt-Checkpoints.
 */
struct UndoCheckpointInfo {
    std::string timestamp;      ///< Technischer Ordnername "YYYYMMDD_HHMMSS"
    std::string formatted_time; ///< Menschenlesbarer Zeitstempel "DD.MM.YYYY HH:MM:SS"
    std::string details;        ///< Enthaltene gesicherte Verzeichnisse/Dateien
};

/**
 * @class UndoDialog
 * @brief Modaler Dialog zur interaktiven Checkpoint-Auswahl und Rollback-Ausführung.
 */
class UndoDialog : public Gtk::Window {
public:
    using UndoExecutedCallback = std::function<void(const std::string& selected_timestamp, size_t trashed_count)>;

    /**
     * @brief Konstruktor für den UndoDialog.
     * @param parent Übergeordnetes Hauptfenster.
     * @param project_dir Basisverzeichnis des Zielprojekts.
     * @param on_undo_executed Callback nach erfolgreichem Rollback und Mülleimer-Bereinigung.
     */
    UndoDialog(Gtk::Window& parent, const std::string& project_dir, UndoExecutedCallback on_undo_executed = nullptr);

    /**
     * @brief Standard-Destruktor.
     */
    ~UndoDialog() override = default;

private:
    struct ModelColumns : public Gtk::TreeModel::ColumnRecord {
        ModelColumns() {
            add(m_col_time);
            add(m_col_id);
            add(m_col_details);
        }
        Gtk::TreeModelColumn<Glib::ustring> m_col_time;    ///< Lesbare Zeitangabe
        Gtk::TreeModelColumn<Glib::ustring> m_col_id;      ///< Technischer Zeitstempel-Schlüssel
        Gtk::TreeModelColumn<Glib::ustring> m_col_details; ///< Vorhandene Komponenten (src, include, Makefile)
    };

    void loadCheckpoints();
    void onSelectionChanged();
    void executeUndo();
    void onDeleteAllCheckpoints();

    std::string m_ProjectDir;
    UndoExecutedCallback m_OnUndoExecuted;

    ModelColumns m_Columns;
    Glib::RefPtr<Gtk::TreeStore> m_TreeModel;
    Gtk::TreeView m_TreeView;

    Gtk::Box m_MainBox{Gtk::Orientation::VERTICAL, 10};
    // ToDo: Internationalisierung
    Gtk::Label m_HeaderLabel{"Wähle einen Sicherungspunkt aus, zu dem zurückgekehrt werden soll:", Gtk::Align::START};
    Gtk::ScrolledWindow m_ScrolledWindow;
    Gtk::Label m_StatusLabel{"Keine Sicherungspunkte vorhanden.", Gtk::Align::START};

    Gtk::Box m_BottomBox{Gtk::Orientation::HORIZONTAL, 10};
    Gtk::Button m_BtnDeleteAll{"Alle Sicherungen löschen"};
    Gtk::Button m_BtnCancel{"Abbrechen"};
    Gtk::Button m_BtnUndo{"Undo"};
};

} // namespace gui::dialogs