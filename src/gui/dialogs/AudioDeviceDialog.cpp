/**
 * @file AudioDeviceDialog.cpp
 * @brief Implementierung des Einstellungsdialogs zur Auswahl von Audio-Ausgabegeräten.
 */
#include "gui/dialogs/AudioDeviceDialog.hpp"
#include "core/I18n.h"
#include "ConfigManager.hpp"
#include "IniConfig.hpp"
#include <gtkmm/stringlist.h>
#include <cstdio>
#include <sstream>
#include <regex>

namespace gui::dialogs {

/**
 * @brief Ermittelt alle verfügbaren ALSA-Wiedergabegeräte auf dem System.
 *
 * Führt ‘aplay -l‘ über eine Pipe aus und analysiert die Ausgabe zeilenweise
 * mittels regulärer Ausdrücke, um Soundkarten und Gerätenummern zu extrahieren.
 * Am Ende wird immer auch das ALSA-Standardgerät ("default") hinzugefügt.
 *
 * @return std::vector<AudioDeviceInfo> Liste der erkannten Audio-Wiedergabegeräte.
 */
std::vector<AudioDeviceInfo> AudioDeviceDialog::queryAvailablePlaybackDevices() {
    std::vector<AudioDeviceInfo> devices;
    FILE* pipe = popen("aplay -l 2>/dev/null", "r");
    if (!pipe) {
        devices.push_back({"System Default (default)", "default"});
        return devices;
    }

    char buffer[256];
    std::string result = "";
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        result += buffer;
    }
    pclose(pipe);

    std::istringstream stream(result);
    std::string line;
    std::regex card_regex(R"((?:Karte|card)\s+(\d+):\s+([^,]+).*?(?:Gerät|device)\s+(\d+):\s+([^\[]+))", std::regex_constants::icase);

    while (std::getline(stream, line)) {
        std::smatch match;
        if (std::regex_search(line, match, card_regex)) {
            std::string card_num = match[1];
            std::string card_name = match[2];
            std::string dev_num = match[3];
            std::string dev_name = match[4];

            auto trim = [](std::string& s) {
                size_t first = s.find_first_not_of(" \t\r\n");
                if (first == std::string::npos) { s.clear(); return; }
                size_t last = s.find_last_not_of(" \t\r\n");
                s = s.substr(first, (last - first + 1));
            };

            trim(card_name);
            trim(dev_name);

            AudioDeviceInfo dev;
            dev.display_name = card_name + " - " + dev_name + " (plughw:" + card_num + "," + dev_num + ")";
            dev.alsa_id = "plughw:" + card_num + "," + dev_num;
            devices.push_back(dev);
        }
    }

    devices.push_back({"System Default (default)", "default"});
    return devices;
}

/**
 * @brief Konstruktor für den AudioDeviceDialog.
 *
 * Initialisiert das Dialogfenster modal zum Elternfenster, befüllt das Dropdown-Menü
 * mit den erkannten Audioausgabegeräten und wählt das aktuell in der Konfigurationsdatei
 * (projekt.ini) hinterlegte Gerät vor.
 *
 * @param parent Das übergeordnete Gtk::Window, zu dem dieser Dialog modal gehört.
 * @param on_selected Callback-Funktion, die bei Klick auf "Übernehmen" mit der gewählten
 *                    ALSA-Gerätekennung und dem Anzeigenamen aufgerufen wird.
 */
AudioDeviceDialog::AudioDeviceDialog(Gtk::Window& parent, DeviceSelectedCallback on_selected)
    : m_Callback(std::move(on_selected)),
      m_Devices(queryAvailablePlaybackDevices()) {
    set_title(_("Audio-Ausgabegerät wählen"));
    set_modal(true);
    set_transient_for(parent);
    set_default_size(460, 160);

    m_MainBox.set_margin(16);
    set_child(m_MainBox);

    m_Label.set_text(_("Verfügbare Wiedergabegeräte (ALSA):"));
    m_Label.set_halign(Gtk::Align::START);
    m_MainBox.append(m_Label);

    std::vector<Glib::ustring> display_names;
    for (const auto& dev : m_Devices) {
        display_names.push_back(dev.display_name);
    }
    auto string_list = Gtk::StringList::create(display_names);
    m_Dropdown.set_model(string_list);
    m_Dropdown.set_hexpand(true);
    m_Dropdown.set_tooltip_text(_("ALSA-Wiedergabegerät für die Sprachausgabe (Piper TTS) auswählen"));

    auto iniPath = ConfigManager::getConfigFile();
    IniConfig cfg;
    cfg.load(iniPath.string());
    std::string current_device = cfg.get("Voice", "AudioOutputDevice", "plughw:2,0");

    unsigned int selected_idx = 0;
    for (size_t i = 0; i < m_Devices.size(); ++i) {
        if (m_Devices[i].alsa_id == current_device) {
            selected_idx = static_cast<unsigned int>(i);
            break;
        }
    }
    m_Dropdown.set_selected(selected_idx);
    m_MainBox.append(m_Dropdown);

    m_BtnBox.set_halign(Gtk::Align::END);
    m_BtnApply.set_label(_("Übernehmen"));
    m_BtnApply.set_tooltip_text(_("Ausgewähltes Audiogerät in projekt.ini übernehmen und aktivieren"));
    m_BtnApply.signal_clicked().connect([this, iniPath]() {
        unsigned int idx = m_Dropdown.get_selected();
        if (idx < m_Devices.size()) {
            std::string chosen_id = m_Devices[idx].alsa_id;
            std::string chosen_name = m_Devices[idx].display_name;

            IniConfig save_cfg;
            save_cfg.load(iniPath.string());
            save_cfg.set("Voice", "AudioOutputDevice", chosen_id);
            save_cfg.save(iniPath.string());

            if (m_Callback) {
                m_Callback(chosen_id, chosen_name);
            }
        }
        close();
    });

    m_BtnCancel.set_label(_("Abbrechen"));
    m_BtnCancel.set_tooltip_text(_("Geräteauswahl abbrechen und bisheriges Gerät beibehalten"));
    m_BtnCancel.signal_clicked().connect([this]() {
        close();
    });

    m_BtnBox.append(m_BtnCancel);
    m_BtnBox.append(m_BtnApply);
    m_MainBox.append(m_BtnBox);
}

} // namespace gui::dialogs
