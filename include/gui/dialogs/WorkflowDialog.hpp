#pragma once

#include <gtkmm/window.h>
#include <gtkmm/box.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/textview.h>
#include <gtkmm/button.h>
#include <gtkmm/headerbar.h>
#include <functional>
#include <string>

/**
 * @file WorkflowDialog.hpp
 * @brief Deklaration des Dialogfensters zur Erläuterung des Workflows, der Buttons und Artefakte.
 * @author Gerhard Dickmeis
 * @date 2026-04-03
 */

namespace gui::dialogs {

/**
 * @class WorkflowDialog
 * @brief Modaler Informationsdialog, der die Wirkungsweise der Workflow-Buttons,
 *        die zugehörigen Input/Output-Artefakte und die aktuelle Konfiguration darstellt
 *        inklusive direktem Absprung in den Einstellungsdialog.
 */
class WorkflowDialog : public Gtk::Window {
public:
    using SettingsChangedCallback = std::function<void()>;

    /**
     * @brief Konstruktor für den WorkflowDialog.
     * @param parent Übergeordnetes Hauptfenster.
     * @param on_settings_changed Callback, wenn Einstellungen geändert und gespeichert wurden.
     * @param tooltips_enabled Gibt an, ob Tooltips im Dialog initial aktiv sein sollen.
     */
    WorkflowDialog(Gtk::Window& parent, SettingsChangedCallback on_settings_changed = nullptr, bool tooltips_enabled = true);

    /**
     * @brief Standard-Destruktor.
     */
    ~WorkflowDialog() override = default;

    /**
     * @brief Lädt die aktuelle Konfiguration aus der projekt.ini neu und aktualisiert den Anzeigetext.
     */
    void refreshContent();

    /**
     * @brief Aktiviert oder deaktiviert Tooltips im Dialogfenster rekursiv.
     * @param enabled True für aktivierte Tooltips, False für deaktivierte.
     */
    void applyTooltipsState(bool enabled);

private:
    void openSettingsDialog();

    SettingsChangedCallback m_OnSettingsChanged;
    bool m_TooltipsEnabled{true};

    Gtk::HeaderBar m_HeaderBar;
    Gtk::Box m_MainBox{Gtk::Orientation::VERTICAL, 10};
    Gtk::ScrolledWindow m_ScrolledWindow;
    Gtk::TextView m_TextView;
    Gtk::Box m_BottomBox{Gtk::Orientation::HORIZONTAL, 10};
    Gtk::Button m_BtnSettings;
    Gtk::Button m_BtnClose;
};

} // namespace gui::dialogs
