/**
 * @file WorkflowDialog.cpp
 * @brief Implementierung des Informationsdialogs zur Workflow- und Artefakterklärung.
 * @author Gerhard Dickmeis
 * @date 2026-04-03
 */

#include "gui/dialogs/WorkflowDialog.hpp"
#include "gui/dialogs/SettingsDialog.hpp"
#include "ConfigManager.hpp"
#include "IniConfig.hpp"
#include "core/I18n.h"
#include <glibmm/main.h>
#include <glibmm/ustring.h>
#include <gtk/gtk.h>
#include <sstream>
#include <filesystem>

namespace gui::dialogs {

WorkflowDialog::WorkflowDialog(Gtk::Window& parent, SettingsChangedCallback on_settings_changed, bool tooltips_enabled)
    : m_OnSettingsChanged(std::move(on_settings_changed)),
      m_TooltipsEnabled(tooltips_enabled) {
    set_title(_("Workflow & Artefakte Übersicht"));
    m_HeaderBar.set_show_title_buttons(true);
    set_titlebar(m_HeaderBar);

    set_modal(true);
    set_transient_for(parent);
    if (auto app = parent.get_application()) {
        set_application(app);
    }
    set_resizable(true);
    set_default_size(860, 640);

    m_MainBox.set_margin(12);
    set_child(m_MainBox);

    m_ScrolledWindow.set_vexpand(true);
    m_ScrolledWindow.set_hexpand(true);
    m_ScrolledWindow.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);

    m_TextView.set_editable(false);
    m_TextView.set_monospace(true);
    m_TextView.set_left_margin(12);
    m_TextView.set_right_margin(12);
    m_TextView.set_top_margin(12);
    m_TextView.set_bottom_margin(12);
    m_TextView.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
    m_TextView.set_tooltip_text(_("Detaillierte Funktionsübersicht aller Workflow-Buttons und Artefakte"));
    m_ScrolledWindow.set_child(m_TextView);
    m_MainBox.append(m_ScrolledWindow);

    m_BtnSettings.set_label(_("Einstellungen anpassen..."));
    m_BtnSettings.set_tooltip_text(_("Öffnet den Einstellungsdialog zur Konfiguration von Pfaden und Befehlen"));
    m_BtnSettings.signal_clicked().connect(sigc::mem_fun(*this, &WorkflowDialog::openSettingsDialog));

    auto spacer = Gtk::manage(new Gtk::Box());
    spacer->set_hexpand(true);

    m_BtnClose.set_label(_("Schließen"));
    m_BtnClose.set_tooltip_text(_("Workflow-Übersicht schließen"));
    m_BtnClose.signal_clicked().connect([this]() {
        close();
    });

    m_BottomBox.append(m_BtnSettings);
    m_BottomBox.append(*spacer);
    m_BottomBox.append(m_BtnClose);
    m_MainBox.append(m_BottomBox);

    refreshContent();
    applyTooltipsState(m_TooltipsEnabled);

    if (!m_TooltipsEnabled) {
        Glib::signal_idle().connect_once([this]() {
            applyTooltipsState(false);
        });
    }
}

void WorkflowDialog::applyTooltipsState(bool enabled) {
    m_TooltipsEnabled = enabled;

    auto apply_to_widget = [](auto& self, GtkWidget* w, bool en) -> void {
        if (!w) return;

        if (!en) {
            gtk_widget_set_has_tooltip(w, FALSE);
        } else {
            const char* txt = gtk_widget_get_tooltip_text(w);
            const char* markup = gtk_widget_get_tooltip_markup(w);
            if ((txt && txt[0] != '\0') || (markup && markup[0] != '\0')) {
                gtk_widget_set_has_tooltip(w, TRUE);
            }
        }

        for (GtkWidget* child = gtk_widget_get_first_child(w);
             child != nullptr;
             child = gtk_widget_get_next_sibling(child)) {
            self(self, child, en);
        }
    };

    if (gobj()) {
        apply_to_widget(apply_to_widget, GTK_WIDGET(gobj()), enabled);
    }
}

void WorkflowDialog::refreshContent() {
    auto iniPath = ConfigManager::getConfigFile();
    IniConfig cfg;
    cfg.load(iniPath.string());

    std::filesystem::path localIni = "projekt.ini";
    if (std::filesystem::exists(localIni)) {
        IniConfig localCfg;
        if (localCfg.load(localIni.string())) {
            m_TooltipsEnabled = localCfg.get("General", "EnableTooltips", m_TooltipsEnabled);
        }
    } else {
        m_TooltipsEnabled = cfg.get("General", "EnableTooltips", m_TooltipsEnabled);
    }

    std::string artReq = cfg.get("Commands", "ArtRequirements", "docs/requirements.txt");
    std::string artTask = cfg.get("Commands", "ArtTask", "docs/newtask.txt");
    std::string artMgr = cfg.get("Commands", "ArtManager", "docs/manager_concept.md");
    std::string artDev = cfg.get("Commands", "ArtDeveloper", "docs/developer_concept.md");
    std::string artTest = cfg.get("Commands", "ArtTest", "docs/test_concept.md");
    std::string artDoc = cfg.get("Commands", "ArtDoc", "docs/documentation.pdf");

    std::string cmdWfLoop = cfg.get("Commands", "WorkflowLoop", "./ai_orchestrator loop");
    std::string cmdWfArch = cfg.get("Commands", "WorkflowArchitect", "./ai_orchestrator manager");
    std::string cmdWfDev  = cfg.get("Commands", "WorkflowDeveloper", "./ai_orchestrator developer");
    std::string cmdWfTest = cfg.get("Commands", "WorkflowTester", "./ai_orchestrator tester");
    std::string cmdWfDoc  = cfg.get("Commands", "WorkflowDocumenter", "./ai_orchestrator doc");
    std::string cmdOrch   = cfg.get("Commands", "OrchestratorBin", "./ai_orchestrator");
    bool useInternal      = cfg.get("Commands", "UseInternalOrchestrator", "true") == "true";

    std::ostringstream oss;
    oss << "===============================================================================\n";
    oss << " " << _("AI ENGINEERING WORKSTATION – WORKFLOW & ARTEFAKT-LEITFADEN") << "\n";
    oss << "===============================================================================\n\n";

    oss << _("Die AI Engineering Workstation koordiniert KI-Agenten und Entwicklungswerkzeuge\n"
             "nach den Prinzipien des sauberen C++17 Software-Engineerings.\n"
             "Die Bearbeitung erfolgt phasenbasiert, modular und mit automatischen Sicherheitsnetzen.\n\n");

    oss << "-------------------------------------------------------------------------------\n";
    oss << " 1. " << _("DIE WORKFLOW-BUTTONS IM DETAIL (WAS LÖST WELCHER BUTTON AUS?)") << "\n";
    oss << "-------------------------------------------------------------------------------\n\n";

    // 1.1 Einzelaufgabe / Orchestrator
    oss << "▶ " << _("[Aufgabe starten]  (Einzelaufgabe / TaskExecutor)") << "\n";
    oss << "  • " << _("Aktion:      Führt eine präzise, punktuelle Anpassung oder Fehlerkorrektur aus.") << "\n";
    oss << "  • " << _("Eingabe:     ") << artTask << _(" (sowie bestehender Quellcode in src/ und include/)") << "\n";
    oss << "  • " << _("Ausgabe:     Geänderte Quellcode-Dateien, automatischer Checkpoint in .orchestrator/bck/") << "\n";
    oss << "  • " << _("Befehl:      ") << cmdOrch << " task" << "\n\n";

    // 1.2 Architekt
    oss << "▶ " << _("[Architekt]  (Manager-Rolle)") << "\n";
    oss << "  • " << _("Aktion:      Analysiert die Systemanforderungen und entwirft ein modulares Architekturkonzept.") << "\n";
    oss << "  • " << _("Besonderes:  Erstellt am Ende einen maschinenlesbaren Etappenplan (<plan><step ...>).") << "\n";
    oss << "  • " << _("Eingabe:     ") << artReq << "\n";
    oss << "  • " << _("Ausgabe:     ") << artMgr << "\n";
    oss << "  • " << _("Befehl:      ") << cmdWfArch << "\n\n";

    // 1.3 Developer
    oss << "▶ " << _("[Developer]  (Entwickler-Rolle)") << "\n";
    oss << "  • " << _("Aktion:      Setzt das Architekturkonzept bzw. anstehende Etappen in sauberen C++17-Code um.") << "\n";
    oss << "  • " << _("Besonderes:  Liefert Header (.h) und Quellen (.cpp) mit Doxygen-Doku und Lizenzkopf.") << "\n";
    oss << "  • " << _("Eingabe:     ") << artMgr << _(", bestehender Code") << "\n";
    oss << "  • " << _("Ausgabe:     src/*.cpp, include/*.h, Makefile, ") << artDev << "\n";
    oss << "  • " << _("Befehl:      ") << cmdWfDev << "\n\n";

    // 1.4 Tester
    oss << "▶ " << _("[Tester]  (QA & Security Engineer)") << "\n";
    oss << "  • " << _("Aktion:      Prüft Code auf Compiler-Konsistenz, STL-Container-Vorgaben und Sicherheitsaspekte.") << "\n";
    oss << "  • " << _("Eingabe:     Quellcode (src/, include/), Makefile") << "\n";
    oss << "  • " << _("Ausgabe:     ") << artTest << "\n";
    oss << "  • " << _("Befehl:      ") << cmdWfTest << "\n\n";

    // 1.5 Dokumenter
    oss << "▶ " << _("[Dokumenter]  (Technischer Redakteur)") << "\n";
    oss << "  • " << _("Aktion:      Erstellt aus allen Artefakten und dem realen Quellcode eine Gesamtdokumentation.") << "\n";
    oss << "  • " << _("Eingabe:     ") << artMgr << ", " << artDev << ", " << artTest << _(", Quellcode") << "\n";
    oss << "  • " << _("Ausgabe:     ") << artDoc << "\n";
    oss << "  • " << _("Befehl:      ") << cmdWfDoc << "\n\n";

    // 1.6 Autonomer Loop
    oss << "▶ " << _("[Autonomer Loop]  (Vollautomatisierter Data-Entwicklungszyklus)") << "\n";
    oss << "  • " << _("Aktion:      Führt den gesamten Zyklus etappenweise und autonom aus:") << "\n";
    oss << "               1. " << _("Planung durch Manager (Etappenzerlegung)") << "\n";
    oss << "               2. " << _("Inkrementelle Umsetzung durch Developer") << "\n";
    oss << "               3. " << _("Build & Verifikation durch Builder (make)") << "\n";
    oss << "               4. " << _("Automatischer Korrekturkreis bei Fehlern") << "\n";
    oss << "               5. " << _("Reflexion & Leitplanken-Lernen im Erfahrungsgedächtnis") << "\n";
    oss << "  • " << _("Sicherheit:  Bei Blockern oder Kreisdrehen stoppt Data ('Rote Fahne') und fragt via Chat nach.") << "\n";
    oss << "  • " << _("Befehl:      ") << cmdWfLoop << "\n\n";

    oss << "-------------------------------------------------------------------------------\n";
    oss << " 2. " << _("DERZEITIGE KONFIGURATION (projekt.ini)") << "\n";
    oss << "-------------------------------------------------------------------------------\n\n";

    oss << Glib::ustring::compose(_("• Ausführungsmodus:         %1\n"), (useInternal ? _("Interner C++ Thread (kein Terminalfenster)") : _("Externer Subprozess im Terminal")));
    oss << Glib::ustring::compose(_("• Anforderungsdatei:        %1\n"), artReq);
    oss << Glib::ustring::compose(_("• Task-Arbeitsdatei:        %1\n"), artTask);
    oss << Glib::ustring::compose(_("• Manager-Konzept:          %1\n"), artMgr);
    oss << Glib::ustring::compose(_("• Developer-Konzept:        %1\n"), artDev);
    oss << Glib::ustring::compose(_("• Test-Konzept:             %1\n"), artTest);
    oss << Glib::ustring::compose(_("• Projektdokumentation:     %1\n"), artDoc);
    oss << "\n";

    oss << "-------------------------------------------------------------------------------\n";
    oss << " 3. " << _("WEITERE WERKZEUGE & BEDIENUNGSHINWEISE") << "\n";
    oss << "-------------------------------------------------------------------------------\n\n";

    oss << _("• KI-Chat (Rechts):        Interaktiver Dialog mit Code-Vorschlägen, Drag-and-Drop von Dateien,\n"
             "                           Screenshot-Einfügen (Strg+V) und Rote-Fahne-Interaktion.\n");
    oss << _("• Undo & Baseline (Tools): Rollback auf jeden beliebigen früheren Zustand (.orchestrator/bck/)\n"
             "                           oder Anlegen von benannten Meilensteinen (Baseline).\n");
    oss << _("• Git-Integration:         Vollständige Versionskontrolle im linken Reiter: Staging (+/-),\n"
             "                           KI-Commit-Message-Generierung, Branches, Merge, Push & Pull.\n");
    oss << _("• Build & Debug (Tools):   make clean, make, make dbg, make run sowie interaktives Debugging\n"
             "                           mittels grafischem Debugger (KDbg).\n");

    m_TextView.get_buffer()->set_text(oss.str());
    applyTooltipsState(m_TooltipsEnabled);
}

void WorkflowDialog::openSettingsDialog() {
    auto dlg = new SettingsDialog(*this, [this]() {
        refreshContent();
        if (m_OnSettingsChanged) {
            m_OnSettingsChanged();
        }
    });
    dlg->signal_close_request().connect([dlg]() {
        delete dlg;
        return false;
    }, false);
    dlg->present();

    if (!m_TooltipsEnabled) {
        Glib::signal_idle().connect_once([dlg]() {
            if (dlg && dlg->gobj()) {
                auto apply_to_widget = [](auto& self, GtkWidget* w) -> void {
                    if (!w) return;
                    gtk_widget_set_has_tooltip(w, FALSE);
                    for (GtkWidget* child = gtk_widget_get_first_child(w);
                         child != nullptr;
                         child = gtk_widget_get_next_sibling(child)) {
                        self(self, child);
                    }
                };
                apply_to_widget(apply_to_widget, GTK_WIDGET(dlg->gobj()));
            }
        });
    }
}

} // namespace gui::dialogs
