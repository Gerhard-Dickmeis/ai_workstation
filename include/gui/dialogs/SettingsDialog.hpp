#pragma once

#include <glibmm/i18n.h>
#include <gtkmm/window.h>
#include <gtkmm/box.h>
#include <gtkmm/grid.h>
#include <gtkmm/checkbutton.h>
#include <gtkmm/entry.h>
#include <gtkmm/button.h>
#include <gtkmm/headerbar.h>
#include <gtkmm/notebook.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/textview.h>
#include "core/ExperienceStore.hpp"
#include <string>
#include <vector>
#include <functional>

/**
 * @file SettingsDialog.hpp
 * @brief Deklaration des Dialogfensters zur Bearbeitung der Anwendungseinstellungen und des Erfahrungsgedächtnisses.
 */

namespace gui::dialogs {

/**
 * @class SettingsDialog
 * @brief Dialog zur Konfiguration von Workflow-, Tool-, LLM-Einstellungen sowie Verwaltung der gelernten Leitplanken.
 */
class SettingsDialog : public Gtk::Window {
public:
    using SavedCallback = std::function<void()>;

    explicit SettingsDialog(Gtk::Window& parent, SavedCallback on_saved = nullptr);
    ~SettingsDialog() override = default;

private:
    struct CommandField {
        std::string section;
        std::string key;
        std::string label;
        std::string defaultVal;
    };

    void setupConfigTab();
    void setupExperienceTab();
    void refreshExperienceView();

    SavedCallback m_OnSaved;
    Gtk::HeaderBar m_HeaderBar;
    Gtk::Notebook m_Notebook;
    Gtk::Box m_MainBox{Gtk::Orientation::VERTICAL, 10};

    // Tab 1: Konfiguration
    Gtk::Box m_ConfigTabBox{Gtk::Orientation::VERTICAL, 14};
    Gtk::CheckButton m_ChkInternal{_("Internen C++ Orchestrator verwenden (Thread-Modus)")};
    Gtk::Box m_ColumnsBox{Gtk::Orientation::HORIZONTAL, 24};
    Gtk::Grid m_GridLeft;
    Gtk::Grid m_GridRight;
    std::vector<Gtk::Entry*> m_Entries;

    // Tab 2: Erfahrungsgedächtnis
    Gtk::Box m_ExpTabBox{Gtk::Orientation::VERTICAL, 10};
    Gtk::ScrolledWindow m_ExpScrolledWindow;
    Gtk::TextView m_ExpTextView;
    Gtk::Box m_ExpActionBox{Gtk::Orientation::HORIZONTAL, 8};
    Gtk::Button m_BtnResetExp{_("Erfahrungsgedächtnis zurücksetzen")};
    ExperienceStore m_ExpStore;

    // Bottom Bar
    Gtk::Box m_BtnBox{Gtk::Orientation::HORIZONTAL, 10};
    Gtk::Button m_BtnCancel{_("Abbrechen")};
    Gtk::Button m_BtnSave{_("Speichern")};
};

} // namespace gui::dialogs
