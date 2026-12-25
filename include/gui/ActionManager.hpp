#pragma once

#include <gtkmm.h>
#include <giomm.h>
#include <functional>
#include <memory>
#include <string>

/**
 * @file ActionManager.hpp
 * @brief Definition der ActionManager-Klasse und zugehöriger Callback-Strukturen für Menü- und Shortcut-Aktionen.
 */

namespace gui {

/**
 * @struct ActionCallbacks
 * @brief Bündelt alle Callback-Funktionen für Benutzerinteraktionen aus Menüs, Werkzeugleisten und Tastenkombinationen.
 */
struct ActionCallbacks {
    // --- Datei-Aktionen ---
    std::function<void()> on_file_open;        ///< Callback zum Öffnen einer bestehenden Datei.
    std::function<void()> on_file_save;        ///< Callback zum Speichern der aktuellen Datei.
    std::function<void()> on_file_save_as;     ///< Callback zum Speichern der Datei unter neuem Namen.
    std::function<void()> on_file_print;       ///< Callback zum Drucken der aktuellen Datei.
    std::function<void()> on_file_preview;     ///< Callback für die Druckvorschau.
    std::function<void()> on_file_close;       ///< Callback zum Schließen des aktiven Tabs bzw. der Datei.
    std::function<void()> on_file_find;        ///< Callback zum Öffnen des Suchdialogs.
    std::function<void()> on_file_replace;     ///< Callback zum Öffnen des Ersetzen-Dialogs.
    std::function<void()> on_file_quit;        ///< Callback zum Beenden der Anwendung.

    // --- Projekt-Aktionen ---
    std::function<void()> on_project_new;           ///< Callback zum Erstellen eines neuen Projekts.
    std::function<void()> on_project_switch;        ///< Callback zum Wechseln des aktuellen Projekts.
    std::function<void()> on_project_requirements;  ///< Callback zur Anzeige und Bearbeitung von Projektanforderungen.

    // --- Artefakt- / Rollen-Aktionen ---
    std::function<void()> on_art_manager;      ///< Callback zur Aktivierung der Manager-Ansicht/des Artefakts.
    std::function<void()> on_art_developer;    ///< Callback zur Aktivierung der Entwickler-Ansicht/des Artefakts.
    std::function<void()> on_art_test;         ///< Callback zur Aktivierung der Test-Ansicht/des Artefakts.
    std::function<void()> on_art_doc;          ///< Callback zur Aktivierung der Dokumentations-Ansicht/des Artefakts.

    // --- Workflow-Aktionen ---
    std::function<void()> on_wf_orchestrator;  ///< Callback zum Starten des Orchestrator-Workflows.
    std::function<void()> on_wf_architect;     ///< Callback zum Starten des Architekten-Workflows.
    std::function<void()> on_wf_developer;     ///< Callback zum Starten des Entwickler-Workflows.
    std::function<void()> on_wf_tester;        ///< Callback zum Starten des Tester-Workflows.
    std::function<void()> on_wf_documenter;    ///< Callback zum Starten des Dokumentations-Workflows.
    std::function<void()> on_wf_loop;          ///< Callback zum Ausführen der automatisierten Workflow-Schleife.

    // --- Werkzeug-Aktionen ---
    std::function<void(bool)> on_tool_toggle_tooltips; ///< Callback zum Umschalten der Tooltips (aktiviert/deaktiviert).
    std::function<void()> on_tool_undo;              ///< Callback zum Öffnen der Undo-Verwaltung.
    std::function<void()> on_tool_baseline;          ///< Callback zum Erstellen einer Baseline.
    std::function<void()> on_tool_shell;             ///< Callback zum Öffnen der integrierten Shell / des Terminals.
    std::function<void()> on_tool_make_clean;        ///< Callback zum Ausführen von 'make clean'.
    std::function<void()> on_tool_make;              ///< Callback zum Erstellen des Projekts ('make').
    std::function<void()> on_tool_make_dbg;          ///< Callback zum Erstellen des Projekts mit Debug-Symbolen.
    std::function<void()> on_tool_run;               ///< Callback zum Ausführen des erstellten Programms.
    std::function<void()> on_tool_run_dbg;           ///< Callback zum Starten des Programms im Debug-Modus.
    std::function<void()> on_tool_log_analyzer;      ///< Callback zum Öffnen des Log-Analyzers.

    // --- Sprach- / Audio-Aktionen ---
    std::function<void(bool)> on_tool_toggle_voice;         ///< Callback zum Umschalten der Sprachsteuerung (aktiviert/deaktiviert).
    std::function<void()> on_tool_select_audio_device;      ///< Callback zum Konfigurieren des Audio-Ausgabe-/Eingabegeräts.
    std::function<void()> on_voice_read;                    ///< Callback zum Vorlesen des markierten oder aktiven Textes.
    std::function<void()> on_voice_dictate;                 ///< Callback zum Starten des Diktier- / Spracheingabemodus.

    // --- Git-Aktionen ---
    std::function<void()> on_git_init;              ///< Callback zum Initialisieren eines neuen Git-Repositories.
    std::function<void()> on_git_status;            ///< Callback zum Öffnen/Fokussieren des Git-Panels.
    std::function<void()> on_git_stage_all;         ///< Callback zum Bereitstellen aller geänderten Dateien.
    std::function<void()> on_git_unstage_all;       ///< Callback zum Zurücknehmen aller gestagten Änderungen.
    std::function<void()> on_git_generate_msg;      ///< Callback zur KI-Commit-Message-Generierung.
    std::function<void()> on_git_commit;            ///< Callback zum Erstellen des Commits.
    std::function<void()> on_git_merge;             ///< Callback zum Ausführen eines Git Merges.
    std::function<void()> on_git_push;              ///< Callback zum Übertragen an das Remote-Repository.
    std::function<void()> on_git_pull;              ///< Callback zum Abrufen und Zusammenführen vom Remote-Repository.
    std::function<void()> on_git_fetch;             ///< Callback zum Aktualisieren der Remote-Branches.

    // --- Hilfe-Aktionen ---
    std::function<void()> on_help_workflow;    ///< Callback zum Öffnen der Workflow- und Artefakt-Hilfe.
    std::function<void()> on_help_about;       ///< Callback zum Öffnen des "Über"-Dialogs.
    std::function<void()> on_help_license;     ///< Callback zur Anzeige der Lizenzinformationen.
    std::function<void()> on_help_settings;    ///< Callback zum Öffnen der Anwendungseinstellungen.
};

/**
 * @brief Verwaltet alle Gio::SimpleActions, das Gio::Menu-Modell und Tastatur-Shortcuts.
 */
class ActionManager {
public:
    /**
     * @brief Konstruktor für den ActionManager.
     * @param parentWindow Referenz auf das Hauptfenster, an dem Aktionen und Shortcuts registriert werden.
     * @param callbacks Struktur mit allen auszuführenden Callback-Funktionen.
     * @param voiceEnabled Gibt an, ob die Sprachsteuerung initial aktiviert ist.
     * @param tooltipsEnabled Gibt an, ob Tooltips initial aktiviert sind.
     */
    ActionManager(Gtk::Window& parentWindow, const ActionCallbacks& callbacks, bool voiceEnabled, bool tooltipsEnabled);

    /**
     * @brief Liefert das erzeugte Menümodell zurück.
     * @return Glib::RefPtr<Gio::Menu> Das Menümodell für Menüleisten oder Menüknöpfe.
     */
    Glib::RefPtr<Gio::Menu> getMenuModel() const { return m_MenuModel; }

    /**
     * @brief Aktualisiert die Sensitivität (Aktiviert/Deaktiviert) tab-spezifischer Menüeinträge.
     * @param hasTabs Gibt an, ob mindestens ein Reiter/Dokument im Editor geöffnet ist.
     */
    void updateMenuSensitivities(bool hasTabs);

    /**
     * @brief Aktualisiert die Sensitivität build- und ausführungsbezogener Werkzeugeinträge.
     * @param hasMakefile Gibt an, ob im Projekt ein Makefile für 'make' / 'make clean' vorhanden ist.
     * @param hasDbg Gibt an, ob ein Debug-Build-Target verfügbar ist.
     * @param hasRun Gibt an, ob ein ausführbares Artefakt vorhanden ist.
     * @param hasRunDbg Gibt an, ob die Debug-Ausführung möglich ist.
     */
    void updateToolSensitivities(bool hasMakefile, bool hasDbg, bool hasRun, bool hasRunDbg);

    /**
     * @brief Aktualisiert die Sensitivität der Workflow-Aktionen während der Ausführung.
     * @param isRunning True, wenn derzeit ein Workflow aktiv ausgeführt wird, sonst false.
     */
    void updateWorkflowSensitivities(bool isRunning);

    /**
     * @brief Aktualisiert die Sensitivität der Git-spezifischen Aktionen.
     * @param isRepo True, wenn das Arbeitsverzeichnis ein Git-Repository ist.
     * @param hasStaged True, wenn bereitgestellte Änderungen vorliegen.
     * @param hasChanges True, wenn ungespeicherte / modifizierte Dateien existieren.
     */
    void updateGitSensitivities(bool isRepo, bool hasStaged, bool hasChanges);

    /**
     * @brief Aktualisiert den Zustand der Tooltip-Aktion im Menü.
     * @param enabled Neuer Zustand der Tooltips.
     */
    void setTooltipsEnabled(bool enabled);

private:
    void createActions(Gtk::Window& parentWindow, const ActionCallbacks& callbacks, bool voiceEnabled, bool tooltipsEnabled);
    void setupShortcuts(Gtk::Window& parentWindow);
    void buildMenu();

    Glib::RefPtr<Gio::SimpleActionGroup> m_ActionGroup;  ///< Aktionsgruppe für die Verwaltung der Gio::SimpleActions.
    Glib::RefPtr<Gio::Menu> m_MenuModel;                ///< Root-Menümodell für die Benutzeroberfläche.

    // Aktionen mit dynamischer Aktivierung (Datei)
    Glib::RefPtr<Gio::SimpleAction> m_ActionSave;
    Glib::RefPtr<Gio::SimpleAction> m_ActionSaveAs;
    Glib::RefPtr<Gio::SimpleAction> m_ActionPrint;
    Glib::RefPtr<Gio::SimpleAction> m_ActionPreview;
    Glib::RefPtr<Gio::SimpleAction> m_ActionClose;
    Glib::RefPtr<Gio::SimpleAction> m_ActionFind;
    Glib::RefPtr<Gio::SimpleAction> m_ActionReplace;

    // Aktionen mit dynamischer Aktivierung (Workflow)
    Glib::RefPtr<Gio::SimpleAction> m_ActionWfOrchestrator;
    Glib::RefPtr<Gio::SimpleAction> m_ActionWfLoop;
    Glib::RefPtr<Gio::SimpleAction> m_ActionWfArchitect;
    Glib::RefPtr<Gio::SimpleAction> m_ActionWfDeveloper;
    Glib::RefPtr<Gio::SimpleAction> m_ActionWfTester;
    Glib::RefPtr<Gio::SimpleAction> m_ActionWfDocumenter;

    // Aktionen mit dynamischer Aktivierung (Build & Ausführung & Tools)
    Glib::RefPtr<Gio::SimpleAction> m_ActionTooltips;
    Glib::RefPtr<Gio::SimpleAction> m_ActionToolUndo;
    Glib::RefPtr<Gio::SimpleAction> m_ActionToolBaseline;
    Glib::RefPtr<Gio::SimpleAction> m_ActionMakeClean;
    Glib::RefPtr<Gio::SimpleAction> m_ActionMake;
    Glib::RefPtr<Gio::SimpleAction> m_ActionMakeDbg;
    Glib::RefPtr<Gio::SimpleAction> m_ActionRun;
    Glib::RefPtr<Gio::SimpleAction> m_ActionRunDbg;

    // Git-Aktionen
    Glib::RefPtr<Gio::SimpleAction> m_ActionGitInit;
    Glib::RefPtr<Gio::SimpleAction> m_ActionGitStatus;
    Glib::RefPtr<Gio::SimpleAction> m_ActionGitStageAll;
    Glib::RefPtr<Gio::SimpleAction> m_ActionGitUnstageAll;
    Glib::RefPtr<Gio::SimpleAction> m_ActionGitGenerateMsg;
    Glib::RefPtr<Gio::SimpleAction> m_ActionGitCommit;
    Glib::RefPtr<Gio::SimpleAction> m_ActionGitMerge;
    Glib::RefPtr<Gio::SimpleAction> m_ActionGitPush;
    Glib::RefPtr<Gio::SimpleAction> m_ActionGitPull;
    Glib::RefPtr<Gio::SimpleAction> m_ActionGitFetch;
};

} // namespace gui
