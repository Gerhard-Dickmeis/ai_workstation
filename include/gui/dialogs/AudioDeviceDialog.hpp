#pragma once

#include <gtkmm/window.h>
#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/dropdown.h>
#include <gtkmm/button.h>
#include <string>
#include <vector>
#include <functional>

/**
 * @file AudioDeviceDialog.hpp
 * @brief Deklaration des Dialogfensters zur Erkennung und Auswahl von ALSA-Audiogeräten.
 */

namespace gui::dialogs {

/**
 * @struct AudioDeviceInfo
 * @brief Repräsentiert ein erkanntes ALSA-Audiowiedergabegerät.
 */
struct AudioDeviceInfo {
    std::string display_name; ///< Menschenlesbarer Anzeigename des Geräts.
    std::string alsa_id;      ///< ALSA-Gerätekennung (z. B. "hw:0,0" oder "default").
};

/**
 * @class AudioDeviceDialog
 * @brief Modaler Dialog zur dynamischen Erkennung und Auswahl des ALSA-Audioausgabegeräts.
 *
 * Fragt beim Öffnen die verfügbaren ALSA-Wiedergabegeräte ab und ermöglicht dem Benutzer
 * die Auswahl über ein Dropdown-Menü. Nach Bestätigung wird ein Callback mit den Gerätedaten aufgerufen.
 */
class AudioDeviceDialog : public Gtk::Window {
public:
    /**
     * @brief Callback-Typ für die Benachrichtigung bei Auswahl eines Geräts.
     * @param device_id Die ALSA-Gerätekennung des ausgewählten Geräts.
     * @param display_name Der Anzeigename des ausgewählten Geräts.
     */
    using DeviceSelectedCallback = std::function<void(const std::string& device_id, const std::string& display_name)>;

    /**
     * @brief Konstruiert einen neuen Audio-Device-Dialog.
     * @param parent Das übergeordnete Fenster (Parent-Window), an das dieser Dialog gebunden wird.
     * @param on_selected Optionaler Callback, der bei Klick auf "Übernehmen" ausgelöst wird.
     */
    AudioDeviceDialog(Gtk::Window& parent, DeviceSelectedCallback on_selected = nullptr);

    /**
     * @brief Standard-Destruktor.
     */
    ~AudioDeviceDialog() override = default;

    /**
     * @brief Ermittelt alle derzeit im System verfügbaren ALSA-Wiedergabegeräte.
     * @return Ein Vektor von AudioDeviceInfo-Objekten mit den gefundenen Geräten.
     */
    static std::vector<AudioDeviceInfo> queryAvailablePlaybackDevices();

private:
    DeviceSelectedCallback m_Callback;     ///< Gespeicherte Callback-Funktion für die Geräteübernahme.
    std::vector<AudioDeviceInfo> m_Devices; ///< Liste der ermittelten Audiogeräte.

    Gtk::Box m_MainBox{Gtk::Orientation::VERTICAL, 12};                         ///< Haupt-Container für das vertikale Layout.
    Gtk::Label m_Label{"Verfügbare Wiedergabegeräte (ALSA):", Gtk::Align::START}; ///< Beschriftung für die Geräteauswahl.
    Gtk::DropDown m_Dropdown;                                                  ///< Dropdown-Auswahlfeld für die Audiogeräte.
    Gtk::Box m_BtnBox{Gtk::Orientation::HORIZONTAL, 10};                       ///< Container für die Aktions-Schaltflächen.
    Gtk::Button m_BtnCancel{"Abbrechen"};                                      ///< Schaltfläche zum Verwerfen und Schließen.
    Gtk::Button m_BtnApply{"Übernehmen"};                                      ///< Schaltfläche zur Übernahme der Auswahl.
};

} // namespace gui::dialogs