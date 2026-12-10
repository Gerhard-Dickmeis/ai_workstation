#pragma once

#include <gtkmm/window.h>
#include <gtkmm/box.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/textview.h>
#include <gtkmm/button.h>

/**
 * @file LicenseDialog.hpp
 * @brief Deklaration des Dialogfensters zur Lizenz- und Haftungsanzeige.
 */

namespace gui::dialogs {

/**
 * @class LicenseDialog
 * @brief Modaler Dialog zur Anzeige der MIT-Lizenz und des Haftungsausschlusses.
 *
 * Präsentiert den Lizenztext in einer scrollbaren Textansicht und bietet
 * eine Schließen-Schaltfläche zum Verlassen des Dialogs.
 */
class LicenseDialog : public Gtk::Window {
public:
    /**
     * @brief Konstruiert einen neuen Lizenz-Dialog.
     * @param parent Das übergeordnete Fenster (Parent-Window), an das dieser Dialog gebunden wird.
     */
    explicit LicenseDialog(Gtk::Window& parent);

    /**
     * @brief Standard-Destruktor.
     */
    ~LicenseDialog() override = default;

private:
    Gtk::Box m_MainBox{Gtk::Orientation::VERTICAL, 10};      ///< Haupt-Container für das vertikale Layout.
    Gtk::ScrolledWindow m_ScrolledWindow;                   ///< Scroll-Container für die Textansicht.
    Gtk::TextView m_TextView;                               ///< Textansicht zur Darstellung des Lizenztextes.
    Gtk::Box m_BottomBox{Gtk::Orientation::HORIZONTAL, 10};  ///< Unterer Container für Steuerelemente (Buttons).
    // ToDo: Internationalisierung
    Gtk::Button m_BtnClose{"Schließen"};                     ///< Schaltfläche zum Schließen des Dialogs.
};

} // namespace gui::dialogs