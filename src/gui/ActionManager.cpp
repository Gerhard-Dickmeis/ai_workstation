/**
 * @file ActionManager.cpp
 * @brief Implementierung des ActionManagers zur Verwaltung von Gio::Actions, Menüs und Tastaturkürzeln.
 */

#include "gui/ActionManager.hpp"
#include "core/I18n.h"

namespace gui {

ActionManager::ActionManager(Gtk::Window& parentWindow, const ActionCallbacks& callbacks, bool voiceEnabled, bool tooltipsEnabled) {
    createActions(parentWindow, callbacks, voiceEnabled, tooltipsEnabled);
    setupShortcuts(parentWindow);
    buildMenu();
}

void ActionManager::createActions(Gtk::Window& parentWindow, const ActionCallbacks& callbacks, bool voiceEnabled, bool tooltipsEnabled) {
    m_ActionGroup = Gio::SimpleActionGroup::create();

    auto addSimple = [this](const std::string& name, const std::function<void()>& cb) {
        if (!cb) return Glib::RefPtr<Gio::SimpleAction>();
        auto action = Gio::SimpleAction::create(name);
        action->signal_activate().connect([cb](const Glib::VariantBase&) { cb(); });
        m_ActionGroup->add_action(action);
        return action;
    };

    addSimple("file_open", callbacks.on_file_open);
    m_ActionSave = addSimple("file_save", callbacks.on_file_save);
    m_ActionSaveAs = addSimple("file_save_as", callbacks.on_file_save_as);
    m_ActionPrint = addSimple("file_print", callbacks.on_file_print);
    m_ActionPreview = addSimple("file_preview", callbacks.on_file_preview);
    m_ActionClose = addSimple("file_close", callbacks.on_file_close);
    m_ActionFind = addSimple("file_find", callbacks.on_file_find);
    m_ActionReplace = addSimple("file_replace", callbacks.on_file_replace);
    addSimple("file_quit", callbacks.on_file_quit);

    addSimple("project_new", callbacks.on_project_new);
    addSimple("project_switch", callbacks.on_project_switch);
    addSimple("project_requirements", callbacks.on_project_requirements);

    addSimple("art_manager", callbacks.on_art_manager);
    addSimple("art_developer", callbacks.on_art_developer);
    addSimple("art_test", callbacks.on_art_test);
    addSimple("art_doc", callbacks.on_art_doc);

    m_ActionWfOrchestrator = addSimple("wf_orchestrator", callbacks.on_wf_orchestrator);
    m_ActionWfLoop = addSimple("wf_loop", callbacks.on_wf_loop);
    m_ActionWfArchitect = addSimple("wf_architect", callbacks.on_wf_architect);
    m_ActionWfDeveloper = addSimple("wf_developer", callbacks.on_wf_developer);
    m_ActionWfTester = addSimple("wf_tester", callbacks.on_wf_tester);
    m_ActionWfDocumenter = addSimple("wf_documenter", callbacks.on_wf_documenter);

    if (callbacks.on_tool_toggle_tooltips) {
        m_ActionTooltips = Gio::SimpleAction::create_bool("tool_toggle_tooltips", tooltipsEnabled);
        m_ActionTooltips->signal_change_state().connect([this, cb = callbacks.on_tool_toggle_tooltips](const Glib::VariantBase& val) {
            bool state = Glib::VariantBase::cast_dynamic<Glib::Variant<bool>>(val).get();
            m_ActionTooltips->set_state(Glib::Variant<bool>::create(state));
            cb(state);
        });
        m_ActionGroup->add_action(m_ActionTooltips);
    }

    m_ActionToolUndo = addSimple("tool_undo", callbacks.on_tool_undo);
    m_ActionToolBaseline = addSimple("tool_baseline", callbacks.on_tool_baseline);
    addSimple("tool_shell", callbacks.on_tool_shell);
    m_ActionMakeClean = addSimple("tool_make_clean", callbacks.on_tool_make_clean);
    m_ActionMake = addSimple("tool_make", callbacks.on_tool_make);
    m_ActionMakeDbg = addSimple("tool_make_dbg", callbacks.on_tool_make_dbg);
    m_ActionRun = addSimple("tool_run", callbacks.on_tool_run);
    m_ActionRunDbg = addSimple("tool_run_dbg", callbacks.on_tool_run_dbg);
    addSimple("tool_log_analyzer", callbacks.on_tool_log_analyzer);

    if (callbacks.on_tool_toggle_voice) {
        auto action_voice = Gio::SimpleAction::create_bool("tool_toggle_voice", voiceEnabled);
        action_voice->signal_change_state().connect([action_voice, cb = callbacks.on_tool_toggle_voice](const Glib::VariantBase& val) {
            bool state = Glib::VariantBase::cast_dynamic<Glib::Variant<bool>>(val).get();
            action_voice->set_state(Glib::Variant<bool>::create(state));
            cb(state);
        });
        m_ActionGroup->add_action(action_voice);
    }

    addSimple("tool_select_audio_device", callbacks.on_tool_select_audio_device);
    addSimple("voice_read", callbacks.on_voice_read);
    addSimple("voice_dictate", callbacks.on_voice_dictate);

    // Git-Aktionen
    m_ActionGitInit = addSimple("git_init", callbacks.on_git_init);
    m_ActionGitStatus = addSimple("git_status", callbacks.on_git_status);
    m_ActionGitStageAll = addSimple("git_stage_all", callbacks.on_git_stage_all);
    m_ActionGitUnstageAll = addSimple("git_unstage_all", callbacks.on_git_unstage_all);
    m_ActionGitGenerateMsg = addSimple("git_generate_msg", callbacks.on_git_generate_msg);
    m_ActionGitCommit = addSimple("git_commit", callbacks.on_git_commit);
    m_ActionGitMerge = addSimple("git_merge", callbacks.on_git_merge);
    m_ActionGitPush = addSimple("git_push", callbacks.on_git_push);
    m_ActionGitPull = addSimple("git_pull", callbacks.on_git_pull);
    m_ActionGitFetch = addSimple("git_fetch", callbacks.on_git_fetch);

    addSimple("help_workflow", callbacks.on_help_workflow);
    addSimple("help_about", callbacks.on_help_about);
    addSimple("help_license", callbacks.on_help_license);
    addSimple("help_settings", callbacks.on_help_settings);

    parentWindow.insert_action_group("win", m_ActionGroup);
}

void ActionManager::setupShortcuts(Gtk::Window& parentWindow) {
    auto controller = Gtk::ShortcutController::create();
    controller->set_scope(Gtk::ShortcutScope::GLOBAL);

    auto registerShortcut = [&](const std::string& trigger_str, const std::string& action_name) {
        auto trigger = Gtk::ShortcutTrigger::parse_string(trigger_str);
        if (trigger) {
            auto action = Gtk::NamedAction::create(action_name);
            controller->add_shortcut(Gtk::Shortcut::create(trigger, action));
        }
    };

    registerShortcut("<Control>o", "win.file_open");
    registerShortcut("<Control>s", "win.file_save");
    registerShortcut("<Control><Shift>s", "win.file_save_as");
    registerShortcut("<Control>p", "win.file_print");
    registerShortcut("<Control><Shift>p", "win.file_preview");
    registerShortcut("<Control>w", "win.file_close");
    registerShortcut("<Control>q", "win.file_quit");
    registerShortcut("<Control>f", "win.file_find");
    registerShortcut("<Control>r", "win.file_replace");

    // Git-Shortcuts
    registerShortcut("<Control><Alt>g", "win.git_status");
    registerShortcut("<Control><Alt>a", "win.git_stage_all");
    registerShortcut("<Control><Alt>m", "win.git_generate_msg");
    registerShortcut("<Control><Alt>c", "win.git_commit");
    registerShortcut("<Control><Alt>p", "win.git_push");
    registerShortcut("<Control><Alt>l", "win.git_pull");

    parentWindow.add_controller(controller);
}

void ActionManager::buildMenu() {
    m_MenuModel = Gio::Menu::create();

    auto submenu_file = Gio::Menu::create();
    submenu_file->append(_("Öffnen...\tCtrl+O"), "win.file_open");
    submenu_file->append(_("Suchen...\tCtrl+F"), "win.file_find");
    submenu_file->append(_("Ersetzen...\tCtrl+R"), "win.file_replace");
    submenu_file->append(_("Speichern\tCtrl+S"), "win.file_save");
    submenu_file->append(_("Speichern unter...\tCtrl+Shift+S"), "win.file_save_as");
    submenu_file->append(_("Drucken...\tCtrl+P"), "win.file_print");
    submenu_file->append(_("Vorschau\tCtrl+Shift+P"), "win.file_preview");
    submenu_file->append(_("Schließen\tCtrl+W"), "win.file_close");
    submenu_file->append(_("Beenden\tCtrl+Q"), "win.file_quit");
    m_MenuModel->append_submenu(_("Datei"), submenu_file);

    auto submenu_artifacts = Gio::Menu::create();
    submenu_artifacts->append(_("Manager Konzept"), "win.art_manager");
    submenu_artifacts->append(_("Developer Konzept"), "win.art_developer");
    submenu_artifacts->append(_("Testkonzept"), "win.art_test");
    submenu_artifacts->append(_("Dokumentation"), "win.art_doc");

    auto submenu_project = Gio::Menu::create();
    submenu_project->append(_("Neu..."), "win.project_new");
    submenu_project->append(_("Wechseln..."), "win.project_switch");
    submenu_project->append(_("Requirements öffnen"), "win.project_requirements");
    submenu_project->append_submenu(_("Artefakte"), submenu_artifacts);
    m_MenuModel->append_submenu(_("Projekt"), submenu_project);

    auto submenu_workflow = Gio::Menu::create();
    submenu_workflow->append(_("Einzelaufgabe"), "win.wf_orchestrator");
    submenu_workflow->append(_("Architekt"), "win.wf_architect");
    submenu_workflow->append(_("Developer"), "win.wf_developer");
    submenu_workflow->append(_("Tester"), "win.wf_tester");
    submenu_workflow->append(_("Dokumenter"), "win.wf_documenter");
    submenu_workflow->append(_("Autonomer Loop"), "win.wf_loop");
    m_MenuModel->append_submenu(_("Workflow"), submenu_workflow);

    auto submenu_voice = Gio::Menu::create();
    submenu_voice->append(_("Sprachsystem aktivieren"), "win.tool_toggle_voice");
    submenu_voice->append(_("Ausgabegerät wählen..."), "win.tool_select_audio_device");
    submenu_voice->append(_("Markierung vorlesen"), "win.voice_read");
    submenu_voice->append(_("Hier diktieren"), "win.voice_dictate");

    auto submenu_tools = Gio::Menu::create();
    submenu_tools->append(_("Tooltip"), "win.tool_toggle_tooltips");
    submenu_tools->append(_("Undo..."), "win.tool_undo");
    submenu_tools->append(_("Baseline..."), "win.tool_baseline");
    submenu_tools->append(_("Shell"), "win.tool_shell");
    submenu_tools->append(_("make clean"), "win.tool_make_clean");
    submenu_tools->append(_("make"), "win.tool_make");
    submenu_tools->append(_("make dbg"), "win.tool_make_dbg");
    submenu_tools->append(_("run"), "win.tool_run");
    submenu_tools->append(_("run dbg"), "win.tool_run_dbg");
    submenu_tools->append(_("Log-Analyse..."), "win.tool_log_analyzer");
    submenu_tools->append_submenu(_("Sprachsystem"), submenu_voice);
    m_MenuModel->append_submenu(_("Tools"), submenu_tools);

    auto submenu_git = Gio::Menu::create();
    submenu_git->append(_("Repository initialisieren"), "win.git_init");
    submenu_git->append(_("Git-Panel / Status\tCtrl+Alt+G"), "win.git_status");
    submenu_git->append(_("Alle stagen (+)\tCtrl+Alt+A"), "win.git_stage_all");
    submenu_git->append(_("Alle unstagen (-)"), "win.git_unstage_all");
    submenu_git->append(_("KI-Commit-Message...\tCtrl+Alt+M"), "win.git_generate_msg");
    submenu_git->append(_("Commit ausführen\tCtrl+Alt+C"), "win.git_commit");
    submenu_git->append(_("Branch zusammenführen (Merge)..."), "win.git_merge");
    submenu_git->append(_("Fetch"), "win.git_fetch");
    submenu_git->append(_("Pull (⬇)\tCtrl+Alt+L"), "win.git_pull");
    submenu_git->append(_("Push (⬆)\tCtrl+Alt+P"), "win.git_push");
    m_MenuModel->append_submenu(_("Git"), submenu_git);

    auto submenu_help = Gio::Menu::create();
    submenu_help->append(_("Workflow"), "win.help_workflow");
    submenu_help->append(_("Einstellungen..."), "win.help_settings");
    submenu_help->append(_("Lizenz"), "win.help_license");
    submenu_help->append(_("About"), "win.help_about");
    m_MenuModel->append_submenu(_("Hilfe"), submenu_help);
}

void ActionManager::setTooltipsEnabled(bool enabled) {
    if (m_ActionTooltips) {
        m_ActionTooltips->set_state(Glib::Variant<bool>::create(enabled));
    }
}

void ActionManager::updateMenuSensitivities(bool hasTabs) {
    if (m_ActionSave) m_ActionSave->set_enabled(hasTabs);
    if (m_ActionSaveAs) m_ActionSaveAs->set_enabled(hasTabs);
    if (m_ActionPrint) m_ActionPrint->set_enabled(hasTabs);
    if (m_ActionPreview) m_ActionPreview->set_enabled(hasTabs);
    if (m_ActionClose) m_ActionClose->set_enabled(hasTabs);
    if (m_ActionFind) m_ActionFind->set_enabled(hasTabs);
    if (m_ActionReplace) m_ActionReplace->set_enabled(hasTabs);
}

void ActionManager::updateToolSensitivities(bool hasMakefile, bool hasDbg, bool hasRun, bool hasRunDbg) {
    if (m_ActionMake) m_ActionMake->set_enabled(hasMakefile);
    if (m_ActionMakeClean) m_ActionMakeClean->set_enabled(hasMakefile);
    if (m_ActionMakeDbg) m_ActionMakeDbg->set_enabled(hasDbg);
    if (m_ActionRun) m_ActionRun->set_enabled(hasRun);
    if (m_ActionRunDbg) m_ActionRunDbg->set_enabled(hasRunDbg);
}

void ActionManager::updateWorkflowSensitivities(bool isRunning) {
    if (m_ActionToolUndo) m_ActionToolUndo->set_enabled(!isRunning);
    if (m_ActionToolBaseline) m_ActionToolBaseline->set_enabled(!isRunning);
    if (m_ActionWfOrchestrator) m_ActionWfOrchestrator->set_enabled(!isRunning);
    if (m_ActionWfLoop) m_ActionWfLoop->set_enabled(!isRunning);
    if (m_ActionWfArchitect) m_ActionWfArchitect->set_enabled(!isRunning);
    if (m_ActionWfDeveloper) m_ActionWfDeveloper->set_enabled(!isRunning);
    if (m_ActionWfTester) m_ActionWfTester->set_enabled(!isRunning);
    if (m_ActionWfDocumenter) m_ActionWfDocumenter->set_enabled(!isRunning);
}

void ActionManager::updateGitSensitivities(bool isRepo, bool hasStaged, bool hasChanges) {
    if (m_ActionGitInit) m_ActionGitInit->set_enabled(!isRepo);
    if (m_ActionGitStageAll) m_ActionGitStageAll->set_enabled(isRepo && hasChanges);
    if (m_ActionGitUnstageAll) m_ActionGitUnstageAll->set_enabled(isRepo && hasStaged);
    if (m_ActionGitGenerateMsg) m_ActionGitGenerateMsg->set_enabled(isRepo && (hasStaged || hasChanges));
    if (m_ActionGitCommit) m_ActionGitCommit->set_enabled(isRepo && hasStaged);
    if (m_ActionGitMerge) m_ActionGitMerge->set_enabled(isRepo);
    if (m_ActionGitPush) m_ActionGitPush->set_enabled(isRepo);
    if (m_ActionGitPull) m_ActionGitPull->set_enabled(isRepo);
    if (m_ActionGitFetch) m_ActionGitFetch->set_enabled(isRepo);
}

} // namespace gui
