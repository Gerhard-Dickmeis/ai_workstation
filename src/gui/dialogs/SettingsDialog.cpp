/**
 * @file SettingsDialog.cpp
 * @brief Implementierung des Einstellungsdialogs zur Konfiguration und Verwaltung von Leitplanken/Erfahrungen.
 */

#include "gui/dialogs/SettingsDialog.hpp"
#include "ConfigManager.hpp"
#include "IniConfig.hpp"
#include <gtkmm/label.h>
#include <sstream>

namespace gui::dialogs {

SettingsDialog::SettingsDialog(Gtk::Window& parent, SavedCallback on_saved)
    : m_OnSaved(std::move(on_saved)) {
    set_title("Einstellungen & Erfahrungsgedächtnis");
    m_HeaderBar.set_show_title_buttons(true);
    set_titlebar(m_HeaderBar);

    set_modal(true);
    set_transient_for(parent);
    set_resizable(true);
    set_default_size(980, 560);

    m_MainBox.set_margin(12);
    set_child(m_MainBox);

    setupConfigTab();
    setupExperienceTab();

    m_Notebook.append_page(m_ConfigTabBox, "Workflow & LLM");
    m_Notebook.append_page(m_ExpTabBox, "Erfahrungsgedächtnis (Data)");
    m_MainBox.append(m_Notebook);

    m_BtnBox.set_halign(Gtk::Align::END);
    m_BtnBox.set_margin_top(8);

    m_BtnSave.set_tooltip_text("Konfiguration in der projekt.ini speichern und Dialog schließen");
    m_BtnSave.signal_clicked().connect([this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig cfg;
        cfg.load(iniPath.string());

        for (auto entry : m_Entries) {
            std::string fullKey = entry->get_name();
            size_t delimiterPos = fullKey.find('|');
            std::string section = fullKey.substr(0, delimiterPos);
            std::string key = fullKey.substr(delimiterPos + 1);
            std::string val = entry->get_text();
            cfg.set(section, key, val);
        }

        cfg.set("Commands", "UseInternalOrchestrator", m_ChkInternal.get_active() ? "true" : "false");
        cfg.save(iniPath.string());

        if (m_OnSaved) {
            m_OnSaved();
        }
        close();
    });

    m_BtnCancel.set_tooltip_text("Änderungen an den Einstellungen verwerfen");
    m_BtnCancel.signal_clicked().connect([this]() {
        close();
    });

    m_BtnBox.append(m_BtnCancel);
    m_BtnBox.append(m_BtnSave);
    m_MainBox.append(m_BtnBox);
}

void SettingsDialog::setupConfigTab() {
    auto iniPath = ConfigManager::getConfigFile();
    IniConfig config;
    config.load(iniPath.string());

    bool useInternal = config.get("Commands", "UseInternalOrchestrator", "true") == "true";
    m_ChkInternal.set_active(useInternal);
    m_ChkInternal.set_tooltip_text("Aktiviert: Orchestrator läuft als interner C++ Thread. Deaktiviert: Ausführung als separater Terminal-Subprozess");
    m_ConfigTabBox.append(m_ChkInternal);

    m_GridLeft.set_row_spacing(8);
    m_GridLeft.set_column_spacing(10);
    m_GridLeft.set_hexpand(true);

    m_GridRight.set_row_spacing(8);
    m_GridRight.set_column_spacing(10);
    m_GridRight.set_hexpand(true);

    const std::vector<CommandField> fields = {
        {"Gemini", "ModelId", "Gemini Modell-ID:", "gemini-3.8-flash"},
        {"Gemini", "Timeout Seconds", "Gemini Timeout (Sekunden):", "180"},
        {"Llama", "ModelId", "Llama Modell-ID:", "llama3"},
        {"Llama", "Endpoint", "Llama Endpunkt URL:", "http://localhost:11434/v1"},
        {"Llama", "Timeout Seconds", "Llama Timeout (Sekunden):", "180"},
        {"Commands", "WorkflowLoop", "Autonomer Loop Befehl:", "./ai_orchestrator loop"},
        {"Commands", "WorkflowArchitect", "Architekt Befehl:", "./ai_orchestrator manager"},
        {"Commands", "WorkflowDeveloper", "Developer Befehl:", "./ai_orchestrator developer"},
        {"Commands", "WorkflowTester", "Tester Befehl:", "./ai_orchestrator tester"},
        {"Commands", "WorkflowDocumenter", "Dokumenter Befehl:", "./ai_orchestrator doc"},
        {"Commands", "OrchestratorBin", "Orchestrator Binary:", "./ai_orchestrator"},
        {"Commands", "ToolMakeClean", "Make Clean Befehl:", "make clean"},
        {"Commands", "ToolMake", "Make Befehl:", "make"},
        {"Commands", "ToolMakeDbg", "Make Debug Befehl:", "make dbg"},
        {"Commands", "ToolRun", "Run Befehl:", "make run"},
        {"Commands", "ToolRunDbg", "Run Debug Befehl:", "make run-dbg"},
        {"Commands", "ArtManager", "Manager Konzept:", "docs/manager_concept.md"},
        {"Commands", "ArtDeveloper", "Developer Konzept:", "docs/developer_concept.md"},
        {"Commands", "ArtTest", "Testkonzept:", "docs/test_concept.md"},
        {"Commands", "ArtDoc", "Dokumentation:", "docs/documentation.pdf"},
        {"Commands", "ArtTask", "Task-Datei:", "docs/newtask.txt"},
        {"Commands", "ArtRequirements", "Requirements-Datei:", "docs/requirements.txt"}
    };

    constexpr size_t splitIndex = 11;

    for (size_t i = 0; i < fields.size(); ++i) {
        const auto& field = fields[i];
        auto lbl = Gtk::manage(new Gtk::Label(field.label, Gtk::Align::START));
        auto entry = Gtk::manage(new Gtk::Entry());
        std::string val = config.get(field.section, field.key, field.defaultVal);
        entry->set_text(val);
        entry->set_hexpand(true);
        entry->set_tooltip_text("Einstellung [" + field.section + "] " + field.key + " (Standard: " + field.defaultVal + ")");

        if (i < splitIndex) {
            int row = static_cast<int>(i);
            m_GridLeft.attach(*lbl, 0, row, 1, 1);
            m_GridLeft.attach(*entry, 1, row, 1, 1);
        } else {
            int row = static_cast<int>(i - splitIndex);
            m_GridRight.attach(*lbl, 0, row, 1, 1);
            m_GridRight.attach(*entry, 1, row, 1, 1);
        }

        entry->set_name(field.section + "|" + field.key);
        m_Entries.push_back(entry);
    }

    m_ColumnsBox.append(m_GridLeft);
    m_ColumnsBox.append(m_GridRight);
    m_ConfigTabBox.append(m_ColumnsBox);
}

void SettingsDialog::setupExperienceTab() {
    m_ExpScrolledWindow.set_vexpand(true);
    m_ExpScrolledWindow.set_hexpand(true);
    m_ExpScrolledWindow.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);

    m_ExpTextView.set_editable(false);
    m_ExpTextView.set_monospace(true);
    m_ExpTextView.set_tooltip_text("Aktuelle Leitplanken, Reifegrade und Erfolgsbilanz des Data-Erfahrungsgedächtnisses");
    m_ExpScrolledWindow.set_child(m_ExpTextView);
    m_ExpTabBox.append(m_ExpScrolledWindow);

    m_ExpActionBox.set_halign(Gtk::Align::START);
    m_BtnResetExp.set_tooltip_text("Löscht alle gelernten Leitplanken und setzt Reifegrade aller Domänen auf 1 zurück");
    m_BtnResetExp.signal_clicked().connect([this]() {
        m_ExpStore.resetAll();
        refreshExperienceView();
    });
    m_ExpActionBox.append(m_BtnResetExp);
    m_ExpTabBox.append(m_ExpActionBox);

    refreshExperienceView();
}

void SettingsDialog::refreshExperienceView() {
    m_ExpStore.load();
    auto list = m_ExpStore.getAllExperiences();

    std::ostringstream oss;
    oss << "=======================================================================\n";
    oss << " DATA ERFAHRUNGSGEDÄCHTNIS & REIFEGRAD-ÜBERSICHT\n";
    oss << "=======================================================================\n\n";

    for (const auto& exp : list) {
        std::string levelStr = "1 (Einsteiger / Hänschen)";
        if (exp.maturityLevel == 2) levelStr = "2 (Fortgeschritten)";
        else if (exp.maturityLevel == 3) levelStr = "3 (Erfahren / Hans)";

        oss << "Domäne:        " << exp.domain << "\n";
        oss << "Reifegrad:     " << levelStr << "\n";
        oss << "Erfolgsbilanz: " << exp.successCount << " Erfolge / " << exp.failureCount << " Fehlschläge\n";
        oss << "Leitplanken (" << exp.guardrails.size() << "):\n";
        if (exp.guardrails.empty()) {
            oss << "  (Noch keine Leitplanken hinterlegt)\n";
        } else {
            for (size_t i = 0; i < exp.guardrails.size(); ++i) {
                oss << "  [" << (i + 1) << "] " << exp.guardrails[i] << "\n";
            }
        }
        oss << "-----------------------------------------------------------------------\n";
    }

    m_ExpTextView.get_buffer()->set_text(oss.str());
}

} // namespace gui::dialogs
