/**
 * @file ActionManager.cpp
 * @brief Implementierung des ActionManagers zur Verwaltung von Gio::Actions, Menüs und Tastaturkürzeln.
 */

#include "gui/ActionManager.hpp"

namespace gui {

ActionManager::ActionManager(Gtk::Window& parentWindow, const ActionCallbacks& callbacks, bool voiceEnabled) {
    createActions(parentWindow, callbacks, voiceEnabled);
    setupShortcuts(parentWindow);
    buildMenu();
}

void ActionManager::createActions(Gtk::Window& parentWindow, const ActionCallbacks& callbacks, bool voiceEnabled) {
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
        auto action_voice = Gio::SimpleAction::create("tool_toggle_voice", Glib::Variant<bool>::create(voiceEnabled));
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
    m_ActionGitPush = addSimple("git_push", callbacks.on_git_push);
    m_ActionGitPull = addSimple("git_pull", callbacks.on_git_pull);
    m_ActionGitFetch = addSimple("git_fetch", callbacks.on_git_fetch);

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
    submenu_file->append("Öffnen...\tCtrl+O", "win.file_open");
    submenu_file->append("Suchen...\tCtrl+F", "win.file_find");
    submenu_file->append("Ersetzen...\tCtrl+R", "win.file_replace");
    submenu_file->append("Speichern\tCtrl+S", "win.file_save");
    submenu_file->append("Speichern unter...\tCtrl+Shift+S", "win.file_save_as");
    submenu_file->append("Drucken...\tCtrl+P", "win.file_print");
    submenu_file->append("Vorschau\tCtrl+Shift+P", "win.file_preview");
    submenu_file->append("Schließen\tCtrl+W", "win.file_close");
    submenu_file->append("Beenden\tCtrl+Q", "win.file_quit");
    m_MenuModel->append_submenu("File", submenu_file);

    auto submenu_artifacts = Gio::Menu::create();
    submenu_artifacts->append("Manager Konzept", "win.art_manager");
    submenu_artifacts->append("Developer Konzept", "win.art_developer");
    submenu_artifacts->append("Testkonzept", "win.art_test");
    submenu_artifacts->append("Dokumentation", "win.art_doc");

    auto submenu_project = Gio::Menu::create();
    submenu_project->append("Neu...", "win.project_new");
    submenu_project->append("Wechseln...", "win.project_switch");
    submenu_project->append("Requirements öffnen", "win.project_requirements");
    submenu_project->append_submenu("Artefakte", submenu_artifacts);
    m_MenuModel->append_submenu("Projekt", submenu_project);

    auto submenu_workflow = Gio::Menu::create();
    submenu_workflow->append("Einzelaufgabe", "win.wf_orchestrator");
    submenu_workflow->append("Architekt", "win.wf_architect");
    submenu_workflow->append("Developer", "win.wf_developer");
    submenu_workflow->append("Tester", "win.wf_tester");
    submenu_workflow->append("Dokumenter", "win.wf_documenter");
    submenu_workflow->append("Autonomer Loop", "win.wf_loop");
    m_MenuModel->append_submenu("Workflow", submenu_workflow);

    auto submenu_voice = Gio::Menu::create();
    submenu_voice->append("Sprachsystem aktivieren", "win.tool_toggle_voice");
    submenu_voice->append("Ausgabegerät wählen...", "win.tool_select_audio_device");
    submenu_voice->append("Markierung vorlesen", "win.voice_read");
    submenu_voice->append("Hier diktieren", "win.voice_dictate");

    auto submenu_tools = Gio::Menu::create();
    submenu_tools->append("Undo...", "win.tool_undo");
    submenu_tools->append("Baseline...", "win.tool_baseline");
    submenu_tools->append("Shell", "win.tool_shell");
    submenu_tools->append("make clean", "win.tool_make_clean");
    submenu_tools->append("make", "win.tool_make");
    submenu_tools->append("make dbg", "win.tool_make_dbg");
    submenu_tools->append("run", "win.tool_run");
    submenu_tools->append("run dbg", "win.tool_run_dbg");
    submenu_tools->append("Log-Analyse...", "win.tool_log_analyzer");
    submenu_tools->append_submenu("Sprachsystem", submenu_voice);
    m_MenuModel->append_submenu("Tools", submenu_tools);

    auto submenu_git = Gio::Menu::create();
    submenu_git->append("Repository initialisieren", "win.git_init");
    submenu_git->append("Git-Panel / Status\tCtrl+Alt+G", "win.git_status");
    submenu_git->append("Alle stagen (+)\tCtrl+Alt+A", "win.git_stage_all");
    submenu_git->append("Alle unstagen (-)", "win.git_unstage_all");
    submenu_git->append("KI-Commit-Message...\tCtrl+Alt+M", "win.git_generate_msg");
    submenu_git->append("Commit ausführen\tCtrl+Alt+C", "win.git_commit");
    submenu_git->append("Fetch", "win.git_fetch");
    submenu_git->append("Pull (⬇)\tCtrl+Alt+L", "win.git_pull");
    submenu_git->append("Push (⬆)\tCtrl+Alt+P", "win.git_push");
    m_MenuModel->append_submenu("Git", submenu_git);

    auto submenu_help = Gio::Menu::create();
    submenu_help->append("About", "win.help_about");
    submenu_help->append("Lizenz", "win.help_license");
    submenu_help->append("Einstellungen...", "win.help_settings");
    m_MenuModel->append_submenu("Hilfe", submenu_help);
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
    if (m_ActionGitPush) m_ActionGitPush->set_enabled(isRepo);
    if (m_ActionGitPull) m_ActionGitPull->set_enabled(isRepo);
    if (m_ActionGitFetch) m_ActionGitFetch->set_enabled(isRepo);
}

} // namespace gui
