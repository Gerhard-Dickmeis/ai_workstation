#pragma once

#include <gtkmm/window.h>
#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/entry.h>
#include <gtkmm/button.h>
#include <string>
#include <functional>

/**
 * @file BaselineDialog.hpp
 * @brief Deklaration des Dialogfensters zur Benennung und Erstellung einer Sourcecode-Baseline.
 * @author Gerhard Dickmeis
 * @date 2026-04-01
 */

namespace gui::dialogs {

/**
 * @class BaselineDialog
 * @brief Modaler Dialog zur Eingabe eines Baselinennamens für das Erzeugen eines Rollback-Checkpoints.
 */
class BaselineDialog : public Gtk::Window {
public:
    using BaselineCreatedCallback = std::function<void(const std::string& baseline_name)>;

    /**
     * @brief Konstruktor für den BaselineDialog.
     * @param parent Übergeordnetes Hauptfenster.
     * @param on_created Callback-Funktion bei Bestätigung der Baseline-Erstellung.
     */
    BaselineDialog(Gtk::Window& parent, BaselineCreatedCallback on_created = nullptr);

    /**
     * @brief Standard-Destruktor.
     */
    ~BaselineDialog() override = default;

private:
    BaselineCreatedCallback m_Callback;
    // ToDo: Internationalisierung
    Gtk::Box m_MainBox{Gtk::Orientation::VERTICAL, 10};
    Gtk::Label m_Label{"Name der Baseline eingeben:", Gtk::Align::START};
    Gtk::Entry m_Entry;
    Gtk::Box m_BtnBox{Gtk::Orientation::HORIZONTAL, 10};
    Gtk::Button m_BtnCancel{"Abbrechen"};
    Gtk::Button m_BtnCreate{"Baseline erstellen"};
};

} // namespace gui::dialogs
