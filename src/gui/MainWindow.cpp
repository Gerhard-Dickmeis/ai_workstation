/**
 * @file MainWindow.cpp
 * @brief Implementierung der Klasse MainWindow als Mediator für UI-Komponenten mit Git-, Rote-Fahne- und Undo-Unterstützung.
 * @author Gerhard
 */

#include "gui/MainWindow.hpp"
#include "gui/dialogs/SettingsDialog.hpp"
#include "gui/dialogs/WorkflowDialog.hpp"
#include "gui/dialogs/AudioDeviceDialog.hpp"
#include "gui/dialogs/LogAnalyzerDialog.hpp"
#include "gui/dialogs/LicenseDialog.hpp"
#include "gui/dialogs/UndoDialog.hpp"
#include "gui/dialogs/BaselineDialog.hpp"
#include "core/Orchestrator.hpp"
#include "core/AgentExecutor.hpp"
#include "core/I18n.h"
#include <glibmm/ustring.h>
#include "ConfigManager.hpp"
#include "IniConfig.hpp"
#include "BuildInfo.hpp"
#include <gtk/gtk.h>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <thread>

MainWindow::MainWindow() : m_Initializing(true), m_AliveFlag(std::make_shared<bool>(true)) {
    set_title(_("AI Engineering Workstation"));

    // Zentralen LogManager einrichten und Standard-Streams (cout/cerr) auf das Logfenster umleiten
    core::LogManager::getInstance().setLogCallback([this](const std::string& msg) {
        logMessage(msg);
    });
    core::LogManager::getInstance().enableStreamRedirection();

    // Logger für ProjectManager und WorkflowController einrichten
    m_ProjectManager.setLogCallback([this](const std::string& msg) {
        logMessage(msg);
    });

    m_WorkflowController = std::make_unique<core::WorkflowController>(
        m_ProjectManager,
        [this](const std::string& msg) { logMessage(msg); },
        [this](bool running) { updateWorkflowButtons(running); }
    );

    auto iniPath = ConfigManager::getConfigFile();
    IniConfig config;
    config.load(iniPath.string());

    bool configChanged = false;

    // Standard-Workflows initialisieren
    if (config.get("Commands", "WorkflowLoop", "").empty()) { config.set("Commands", "WorkflowLoop", "./ai_orchestrator loop"); configChanged = true; }
    if (config.get("Commands", "WorkflowArchitect", "").empty()) { config.set("Commands", "WorkflowArchitect", "./ai_orchestrator manager"); configChanged = true; }
    if (config.get("Commands", "WorkflowDeveloper", "").empty()) { config.set("Commands", "WorkflowDeveloper", "./ai_orchestrator developer"); configChanged = true; }
    if (config.get("Commands", "WorkflowTester", "").empty()) { config.set("Commands", "WorkflowTester", "./ai_orchestrator tester"); configChanged = true; }
    if (config.get("Commands", "WorkflowDocumenter", "").empty()) { config.set("Commands", "WorkflowDocumenter", "./ai_orchestrator doc"); configChanged = true; }

    // Tool-Kommandos
    if (config.get("Commands", "ToolMakeClean", "").empty()) { config.set("Commands", "ToolMakeClean", "make clean"); configChanged = true; }
    if (config.get("Commands", "ToolMake", "").empty()) { config.set("Commands", "ToolMake", "make"); configChanged = true; }
    if (config.get("Commands", "ToolMakeDbg", "").empty()) { config.set("Commands", "ToolMakeDbg", "make dbg"); configChanged = true; }
    if (config.get("Commands", "ToolRun", "").empty()) { config.set("Commands", "ToolRun", "make run"); configChanged = true; }
    if (config.get("Commands", "ToolRunDbg", "").empty()) { config.set("Commands", "ToolRunDbg", "make run-dbg"); configChanged = true; }

    // Artefakte
    if (config.get("Commands", "ArtManager", "").empty()) { config.set("Commands", "ArtManager", "docs/manager_concept.md"); configChanged = true; }
    if (config.get("Commands", "ArtDeveloper", "").empty()) { config.set("Commands", "ArtDeveloper", "docs/developer_concept.md"); configChanged = true; }
    if (config.get("Commands", "ArtTest", "").empty()) { config.set("Commands", "ArtTest", "docs/test_concept.md"); configChanged = true; }
    if (config.get("Commands", "ArtDoc", "").empty()) { config.set("Commands", "ArtDoc", "docs/documentation.pdf"); configChanged = true; }
    if (config.get("Commands", "ArtTask", "").empty()) { config.set("Commands", "ArtTask", "docs/newtask.txt"); configChanged = true; }
    if (config.get("Commands", "ArtRequirements", "").empty()) { config.set("Commands", "ArtRequirements", "docs/requirements.txt"); configChanged = true; }
    if (config.get("Commands", "UseInternalOrchestrator", "").empty()) { config.set("Commands", "UseInternalOrchestrator", "true"); configChanged = true; }

    // Gemini-Defaults
    if (config.get("Gemini", "ModelId", "").empty()) { config.set("Gemini", "ModelId", "gemini-3.8-flash"); configChanged = true; }
    if (config.get("Gemini", "Timeout Seconds", "").empty()) { config.set("Gemini", "Timeout Seconds", 180); configChanged = true; }

    // Llama-Defaults: Nur ergänzen, wenn [Llama] bereits konfiguriert ist, um keine leeren Sektionen zu erzwingen
    if (config.hasSection("Llama")) {
        if (config.get("Llama", "ModelId", "").empty()) { config.set("Llama", "ModelId", "llama3"); configChanged = true; }
        if (config.get("Llama", "Endpoint", "").empty()) { config.set("Llama", "Endpoint", "http://localhost:11434/v1"); configChanged = true; }
        if (config.get("Llama", "Timeout Seconds", "").empty()) { config.set("Llama", "Timeout Seconds", 180); configChanged = true; }
    }

    // Sprachsystem-Defaults
    if (config.get("Voice", "Enabled", "").empty()) { config.set("Voice", "Enabled", false); configChanged = true; }
    if (config.get("Voice", "WhisperModel", "").empty()) { config.set("Voice", "WhisperModel", "models/ggml-base.bin"); configChanged = true; }
    if (config.get("Voice", "PiperModel", "").empty()) { config.set("Voice", "PiperModel", "models/de_DE-thorsten-medium.onnx"); configChanged = true; }
    if (config.get("Voice", "AudioOutputDevice", "").empty()) { config.set("Voice", "AudioOutputDevice", "plughw:2,0"); configChanged = true; }

    // Tooltips-Default
    if (config.get("General", "EnableTooltips", "").empty()) { config.set("General", "EnableTooltips", true); configChanged = true; }

    if (configChanged) {
        config.save(iniPath.string());
    }

    std::string current_project = m_ProjectManager.initializeDefaultProject();

    m_VoiceSystemEnabled = config.get("Voice", "Enabled", false);
    m_TooltipsEnabled = config.get("General", "EnableTooltips", true);

    // Prüfe auch die lokale projekt.ini des aktuellen Projekts
    std::filesystem::path localIni = std::filesystem::path(current_project) / "projekt.ini";
    if (!std::filesystem::exists(localIni) && std::filesystem::exists("projekt.ini")) {
        localIni = "projekt.ini";
    }
    if (std::filesystem::exists(localIni)) {
        IniConfig localCfg;
        if (localCfg.load(localIni.string())) {
            m_TooltipsEnabled = localCfg.get("General", "EnableTooltips", m_TooltipsEnabled);
        }
    }

    int width = config.get("Window", "Width", 1280);
    if (width < 200) width = 1280;
    int height = config.get("Window", "Height", 800);
    if (height < 200) height = 800;

    int left_pos = config.get("Layout", "LeftSplitter", 280);
    int right_pos = config.get("Layout", "RightSplitter", 900);
    int chat_splitter_pos = config.get("Layout", "ChatSplitter", 750);

    m_GitController.setRepoPath(current_project);
    m_GitPanel.set_repo_path(current_project);
    m_FileExplorer.set_root_path(current_project);
    m_EditorView.set_project_root(current_project);
    m_ChatView.set_project_dir(current_project);

    set_default_size(width, height);

    // Callbacks für den ActionManager definieren
    gui::ActionCallbacks callbacks;
    callbacks.on_file_open = [this]() { on_file_open(); };
    callbacks.on_file_save = [this]() {
        m_EditorView.save_current_file();
        logMessage(_("[*] Datei gespeichert.\n"));
        m_FileExplorer.refresh_tree();
        m_GitPanel.refresh();
        updateGitBranchStatus();
    };
    callbacks.on_file_save_as = [this]() { on_file_save_as(); };
    callbacks.on_file_print = [this]() { on_menu_file_print(); };
    callbacks.on_file_preview = [this]() { m_EditorView.preview_document(); };
    callbacks.on_file_close = [this]() { m_EditorView.close_current_tab(); };
    callbacks.on_file_find = [this]() { m_EditorView.show_search_bar(false); };
    callbacks.on_file_replace = [this]() { m_EditorView.show_search_bar(true); };
    callbacks.on_file_quit = [this]() { close(); };

    callbacks.on_project_new = [this]() { on_project_new(); };
    callbacks.on_project_switch = [this]() { on_project_switch(); };
    callbacks.on_project_requirements = [this]() { on_project_edit_requirements(); };

    callbacks.on_art_manager = [this]() { on_artifact_open("ArtManager", "docs/manager_concept.md"); };
    callbacks.on_art_developer = [this]() { on_artifact_open("ArtDeveloper", "docs/developer_concept.md"); };
    callbacks.on_art_test = [this]() { on_artifact_open("ArtTest", "docs/test_concept.md"); };
    callbacks.on_art_doc = [this]() { on_artifact_open("ArtDoc", "docs/documentation.pdf"); };

    callbacks.on_wf_orchestrator = [this]() {
        m_ActiveWorkflowButton = &m_BtnOrchestrator;
        m_WorkflowController->toggleOrchestrator();
    };
    callbacks.on_wf_loop = [this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig config;
        config.load(iniPath.string());        
        m_ActiveWorkflowButton = &m_BtnLoop;
        m_WorkflowController->runWorkflowAgent("Loop", config.get("Commands", "WorkflowLoop", "./ai_orchestrator loop"));
    };
    callbacks.on_wf_architect = [this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig config;
        config.load(iniPath.string());        
        m_ActiveWorkflowButton = &m_BtnManager;
        m_WorkflowController->runWorkflowAgent("Architect", config.get("Commands", "WorkflowArchitect", "./ai_orchestrator manager"));
    };
    callbacks.on_wf_developer = [this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig config;
        config.load(iniPath.string());        
        m_ActiveWorkflowButton = &m_BtnDeveloper;
        m_WorkflowController->runWorkflowAgent("Developer", config.get("Commands", "WorkflowDeveloper", "./ai_orchestrator developer"));
    };
    callbacks.on_wf_tester = [this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig config;
        config.load(iniPath.string());        
        m_ActiveWorkflowButton = &m_BtnTester;
        m_WorkflowController->runWorkflowAgent("Tester", config.get("Commands", "WorkflowTester", "./ai_orchestrator tester"));
    };
    callbacks.on_wf_documenter = [this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig config;
        config.load(iniPath.string());        
        m_ActiveWorkflowButton = &m_BtnDoc;
        m_WorkflowController->runWorkflowAgent("Documenter", config.get("Commands", "WorkflowDocumenter", "./ai_orchestrator doc"));
    };

    callbacks.on_tool_toggle_tooltips = [this](bool state) {
        m_TooltipsEnabled = state;
        applyTooltipsState(m_TooltipsEnabled);

        auto path = ConfigManager::getConfigFile();
        IniConfig cfg;
        cfg.load(path.string());
        cfg.set("General", "EnableTooltips", m_TooltipsEnabled);
        cfg.save(path.string());

        // Auch in der lokalen projekt.ini sichern für vollständige Persistenz
        std::filesystem::path localIni = std::filesystem::path(m_ProjectManager.getCurrentProjectPath()) / "projekt.ini";
        if (std::filesystem::exists(localIni)) {
            IniConfig projCfg;
            projCfg.load(localIni.string());
            projCfg.set("General", "EnableTooltips", m_TooltipsEnabled);
            projCfg.save(localIni.string());
        } else if (std::filesystem::exists("projekt.ini")) {
            IniConfig curCfg;
            curCfg.load("projekt.ini");
            curCfg.set("General", "EnableTooltips", m_TooltipsEnabled);
            curCfg.save("projekt.ini");
        }

        logMessage(m_TooltipsEnabled ? _("[*] Tooltips aktiviert.\n") : _("[*] Tooltips deaktiviert.\n"));
    };

    callbacks.on_tool_undo = [this]() { on_tool_undo(); };
    callbacks.on_tool_baseline = [this]() { on_tool_baseline(); };
    callbacks.on_tool_shell = [this]() { m_WorkflowController->runShell(); };
    callbacks.on_tool_make_clean = [this]() { m_WorkflowController->runMakeClean(); };
    callbacks.on_tool_make = [this]() { m_WorkflowController->runMake(); };
    callbacks.on_tool_make_dbg = [this]() { m_WorkflowController->runMakeDbg(); };
    callbacks.on_tool_run = [this]() { m_WorkflowController->runRun(); };
    callbacks.on_tool_run_dbg = [this]() { m_WorkflowController->runRunDbg(); };

    callbacks.on_tool_log_analyzer = [this]() {
        auto dialog = new gui::dialogs::LogAnalyzerDialog(*this, [this]() {
            auto buf = m_LogTextView.get_buffer();
            return buf ? buf->get_text() : "";
        });
        dialog->signal_close_request().connect([dialog]() { delete dialog; return false; }, false);
        dialog->present();
        if (!m_TooltipsEnabled) {
            applyTooltipsState(false);
            Glib::signal_idle().connect_once([this]() { applyTooltipsState(false); });
        }
    };

    callbacks.on_tool_toggle_voice = [this](bool state) {
        m_VoiceSystemEnabled = state;
        m_BtnMic.set_visible(m_VoiceSystemEnabled);
        m_BtnSpeaker.set_visible(m_VoiceSystemEnabled);
        m_BtnMic.set_tooltip_text(_("Mikrofon-Diktat an Cursorposition im Quelltext starten"));
        m_BtnSpeaker.set_tooltip_text(_("Markierten Quelltext oder ab Cursorposition vorlesen"));

        if (!m_TooltipsEnabled) {
            m_BtnMic.set_has_tooltip(false);
            m_BtnSpeaker.set_has_tooltip(false);
        }

        IniConfig cfg;
        auto path = ConfigManager::getConfigFile();
        cfg.load(path.string());
        cfg.set("Voice", "Enabled", m_VoiceSystemEnabled);
        cfg.save(path.string());

        if (m_VoiceSystemEnabled && m_VoiceEngine) {
            m_VoiceEngine->initialize();
        }
        m_ChatView.set_voice_enabled(m_VoiceSystemEnabled, m_VoiceEngine.get());
    };

    callbacks.on_tool_select_audio_device = [this]() { on_select_audio_device(); };
    callbacks.on_voice_read = [this]() { on_voice_read_selection(); };
    callbacks.on_voice_dictate = [this]() { on_voice_dictate_at_cursor(); };

    // Git Callbacks anbinden
    callbacks.on_git_init = [this]() {
        m_GitPanel.init_repo();
    };
    callbacks.on_git_status = [this]() {
        m_LeftNotebook.set_current_page(1);
        m_GitPanel.refresh();
        updateGitBranchStatus();
    };
    callbacks.on_git_stage_all = [this]() {
        m_GitPanel.stage_all();
    };
    callbacks.on_git_unstage_all = [this]() {
        m_GitPanel.unstage_all();
    };
    callbacks.on_git_generate_msg = [this]() {
        m_LeftNotebook.set_current_page(1);
        m_GitPanel.generate_ai_commit_message();
    };
    callbacks.on_git_commit = [this]() {
        m_LeftNotebook.set_current_page(1);
        m_GitPanel.commit();
    };
    callbacks.on_git_merge = [this]() {
        m_LeftNotebook.set_current_page(1);
        m_GitPanel.open_merge_dialog();
    };
    callbacks.on_git_push = [this]() {
        m_GitPanel.push();
    };
    callbacks.on_git_pull = [this]() {
        m_GitPanel.pull();
    };
    callbacks.on_git_fetch = [this]() {
        m_GitPanel.fetch();
    };

    callbacks.on_help_workflow = [this]() { on_help_workflow(); };

    callbacks.on_help_about = [this]() {
        std::string about_text =
            _("AI Engineering Workstation\n"
              "Autor: Gerhard Dickmeis\n\n"
              "Modulare C++/GTKmm 4 Entwicklungsumgebung für KI-Agenten und interaktive Sitzungen.\n\n") +
            BuildInfo::getSummary();
        auto dialog = Gtk::AlertDialog::create(about_text);
        dialog->show(*this);
    };

    callbacks.on_help_license = [this]() {
        auto dialog = new gui::dialogs::LicenseDialog(*this);
        dialog->signal_close_request().connect([dialog]() { delete dialog; return false; }, false);
        dialog->present();
        if (!m_TooltipsEnabled) {
            applyTooltipsState(false);
            Glib::signal_idle().connect_once([this]() { applyTooltipsState(false); });
        }
    };

    callbacks.on_help_settings = [this]() {
        auto dialog = new gui::dialogs::SettingsDialog(*this, [this]() {
            logMessage(_("[*] Einstellungen und Orchestrator-Modus in projekt.ini aktualisiert.\n"));
            m_ChatView.update_llama_settings();
            updateWorkflowButtons(m_WorkflowController->isRunning());
        });
        dialog->signal_close_request().connect([dialog]() { delete dialog; return false; }, false);
        dialog->present();
        if (!m_TooltipsEnabled) {
            applyTooltipsState(false);
            Glib::signal_idle().connect_once([this]() { applyTooltipsState(false); });
        }
    };

    m_ActionManager = std::make_unique<gui::ActionManager>(*this, callbacks, m_VoiceSystemEnabled, m_TooltipsEnabled);

    setupUI();
    updateToolSensitivities();
    updateGitBranchStatus();

    std::string whisper_model = config.get("Voice", "WhisperModel", "models/ggml-base.bin");
    std::string piper_model = config.get("Voice", "PiperModel", "models/de_DE-thorsten-medium.onnx");

    m_VoiceEngine = std::make_unique<ai::voice::VoiceEngine>(whisper_model, piper_model);
    if (m_VoiceSystemEnabled) {
        m_VoiceEngine->initialize();
    }

    m_VoiceEngine->set_status_callback([this](const std::string& status) {
        logMessage("[Voice] " + status + "\n");
        if (m_VoiceEngine) {
            Glib::signal_idle().connect([this]() {
                if (m_VoiceEngine && m_VoiceEngine->is_speaking()) {
                    m_BtnSpeaker.add_css_class("workflow-running");
                    m_BtnSpeaker.set_tooltip_text(_("Sprachausgabe stoppen (Vorlesen läuft...)"));
                } else {
                    m_BtnSpeaker.remove_css_class("workflow-running");
                    m_BtnSpeaker.set_tooltip_text(_("Markierten Quelltext oder ab Cursorposition vorlesen"));
                }
                if (!m_TooltipsEnabled) {
                    m_BtnSpeaker.set_has_tooltip(false);
                }
                return false;
            });
        }
    });

    m_ChatView.set_voice_enabled(m_VoiceSystemEnabled, m_VoiceEngine.get());
    m_ChatView.set_red_flag_resolver([this](int option, const std::string& hint) {
        logMessage(Glib::ustring::compose(
            _("[*] Rote-Fahne-Auflösung übermittelt: Option %1%2\n"),
            option,
            (hint.empty() ? "" : Glib::ustring::compose(_(" | Hinweis: %1"), hint))));
        m_WorkflowController->resumeOrchestratorAsync(option, hint);
    });

    Glib::signal_idle().connect([this, left_pos, right_pos, chat_splitter_pos]() {
        m_HorizontalPaned.set_position(left_pos);
        m_RightPaned.set_position(right_pos);
        m_EditorChatPaned.set_position(chat_splitter_pos);
        applyTooltipsState(m_TooltipsEnabled);
        m_Initializing = false;
        return false;
    });

    m_HorizontalPaned.property_position().signal_changed().connect([this]() {
        if (m_Initializing) return;
        auto path = ConfigManager::getConfigFile();
        IniConfig cfg;
        cfg.load(path.string());
        cfg.set("Layout", "LeftSplitter", m_HorizontalPaned.get_position());
        cfg.save(path.string());
    });

    m_RightPaned.property_position().signal_changed().connect([this]() {
        if (m_Initializing) return;
        auto path = ConfigManager::getConfigFile();
        IniConfig cfg;
        cfg.load(path.string());
        cfg.set("Layout", "RightSplitter", m_RightPaned.get_position());
        cfg.save(path.string());
    });

    m_EditorChatPaned.property_position().signal_changed().connect([this]() {
        if (m_Initializing) return;
        auto path = ConfigManager::getConfigFile();
        IniConfig cfg;
        cfg.load(path.string());
        cfg.set("Layout", "ChatSplitter", m_EditorChatPaned.get_position());
        cfg.save(path.string());
    });

    m_StatusConnection = Glib::signal_timeout().connect(
        sigc::mem_fun(*this, &MainWindow::checkOrchestratorStatus), 500);

    m_FileExplorer.set_on_content_changed([this]() {
        updateToolSensitivities();
        m_GitPanel.refresh();
        updateGitBranchStatus();
    });
}

MainWindow::~MainWindow() {
    *m_AliveFlag = false;

    if (m_StatusConnection) {
        m_StatusConnection.disconnect();
    }

    core::LogManager::getInstance().disableStreamRedirection();
    core::LogManager::getInstance().clearLogCallback();
}

void MainWindow::applyTooltipsState(bool enabled) {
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

    if (auto app = get_application()) {
        auto win_list = app->get_windows();
        for (auto* win : win_list) {
            if (win && win != this && win->gobj()) {
                apply_to_widget(apply_to_widget, GTK_WIDGET(win->gobj()), enabled);
            }
        }
    }
}

void MainWindow::logMessage(const std::string& message) {
    auto alive = m_AliveFlag;
    Glib::signal_idle().connect([this, alive, message]() {
        if (!alive || !*alive) {
            return false;
        }
        auto buffer = m_LogTextView.get_buffer();
        if (buffer) {
            buffer->insert(buffer->end(), message);
        }
        return false;
    });
}

bool MainWindow::on_close_request() {
    auto iniPath = ConfigManager::getConfigFile();
    IniConfig config;
    config.load(iniPath.string());

    auto cleanValue = [](int val) {
        std::string s = std::to_string(val);
        s.erase(std::remove(s.begin(), s.end(), '.'), s.end());
        return s;
    };

    config.set("Window", "Width", cleanValue(get_width()));
    config.set("Window", "Height", cleanValue(get_height()));
    config.set("Layout", "LeftSplitter", cleanValue(m_HorizontalPaned.get_position()));
    config.set("Layout", "RightSplitter", cleanValue(m_RightPaned.get_position()));
    config.set("Layout", "ChatSplitter", cleanValue(m_EditorChatPaned.get_position()));
    config.set("General", "EnableTooltips", m_TooltipsEnabled);
    config.save(iniPath.string());

    if (m_EditorView.has_unsaved_tabs()) {
        m_EditorView.handle_window_close([this](bool should_close) {
            if (should_close) {
                set_default_size(get_width(), get_height());
                Glib::signal_idle().connect([this]() {
                    close();
                    return false;
                });
            }
        });
        return true;
    }
    return false;
}

void MainWindow::setupUI() {
    m_MainBox.set_orientation(Gtk::Orientation::VERTICAL);
    set_child(m_MainBox);

    m_MenuBar = Gtk::manage(new Gtk::PopoverMenuBar(m_ActionManager->getMenuModel()));
    m_MainBox.append(*m_MenuBar);

    m_Toolbar.set_margin_start(8);
    m_Toolbar.set_margin_end(8);
    m_Toolbar.set_margin_top(6);
    m_Toolbar.set_margin_bottom(6);

    auto css_provider = Gtk::CssProvider::create();
    css_provider->load_from_data(
        ".workflow-running {"
        "  background-color: #2ecc71;"
        "  color: #1b365d;"
        "  font-weight: bold;"
        "  border: 1px solid #27ae60;"
        "}\n"
        ".red-flag-button {"
        "  background-color: #d35400;"
        "  color: #ffffff;"
        "  font-weight: bold;"
        "  border: 1px solid #ba4a00;"
        "}\n"
        ".git-branch-btn {"
        "  font-family: Monospace, sans-serif;"
        "  font-size: 11px;"
        "  padding: 2px 8px;"
        "}\n"
        ".git-dirty {"
        "  color: #e5a50a;"
        "  font-weight: bold;"
        "}\n"
        ".git-clean {"
        "  color: #2ecc71;"
        "}"
    );
    if (auto display = Gdk::Display::get_default()) {
        Gtk::StyleContext::add_provider_for_display(
            display, css_provider, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
        );
    }

    m_BtnOrchestrator.set_label(_("Aufgabe starten"));
    m_BtnManager.set_label(_("Architekt"));
    m_BtnDeveloper.set_label(_("Developer"));
    m_BtnTester.set_label(_("Tester"));
    m_BtnDoc.set_label(_("Dokumenter"));
    m_BtnLoop.set_label(_("Autonomer Loop"));

    m_Toolbar.append(m_BtnOrchestrator);
    m_Toolbar.append(m_BtnManager);
    m_Toolbar.append(m_BtnDeveloper);
    m_Toolbar.append(m_BtnTester);
    m_Toolbar.append(m_BtnDoc);
    m_Toolbar.append(m_BtnLoop);

    m_BtnRedFlag.set_label(_("🚩 Rote Fahne: Data benötigt Rücksprache"));
    m_BtnRedFlag.set_visible(false);
    m_BtnRedFlag.set_tooltip_text(_("🚩 Rote Fahne aktiv: Data benötigt Rücksprache! Klicken, um Lagebericht im Chat zu öffnen"));
    m_BtnRedFlag.signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::on_red_flag_clicked));
    m_Toolbar.append(m_BtnRedFlag);

    m_BtnToggleChat.set_label(_("KI-Chat"));
    m_BtnToggleChat.set_active(false);
    m_BtnToggleChat.set_tooltip_text(_("KI-Chat-Bereich einblenden"));
    m_BtnToggleChat.signal_toggled().connect(sigc::mem_fun(*this, &MainWindow::on_toggle_chat));
    m_Toolbar.append(m_BtnToggleChat);

    // Git Branch Statusanzeige in der Werkzeugleiste
    m_BtnGitBranch.set_label(_("⎇ (kein Git)"));
    m_BtnGitBranch.add_css_class("git-branch-btn");
    m_BtnGitBranch.set_tooltip_text(_("Git-Repository-Status und aktiver Branch (Klicken zum Öffnen des Git-Panels)"));
    m_BtnGitBranch.signal_clicked().connect([this]() {
        m_LeftNotebook.set_current_page(1);
        m_GitPanel.refresh();
        updateGitBranchStatus();
        m_FileExplorer.refresh_tree();
        auto st = m_GitController.getStatus();
        if (st.is_repo) {
            std::string msg = Glib::ustring::compose(
                _("[Git] Repository: %1\n      Branch: %2%3, Geänderte Dateien: %4\n"),
                m_GitController.getRepoPath(),
                st.current_branch,
                (st.upstream_branch.empty() ? "" : Glib::ustring::compose(_(" (Upstream: %1)"), st.upstream_branch)),
                st.files.size());
            logMessage(msg);
        } else {
            logMessage(_("[Git] Aktuelles Verzeichnis ist kein Git-Repository.\n"));
        }
    });
    m_Toolbar.append(m_BtnGitBranch);

    m_BtnMic.set_visible(m_VoiceSystemEnabled);
    m_BtnMic.set_has_frame(false);
    m_BtnMic.set_tooltip_text(_("Mikrofon-Diktat an Cursorposition im Quelltext starten"));
    m_BtnMic.signal_clicked().connect([this]() {
        if (!m_VoiceEngine) return;
        if (m_VoiceEngine->is_listening()) {
            m_VoiceEngine->stop_listening();
            m_BtnMic.remove_css_class("workflow-running");
            m_BtnMic.set_tooltip_text(_("Mikrofon-Diktat an Cursorposition im Quelltext starten"));
            logMessage(_("[Voice] Diktat beendet.\n"));
        } else {
            auto tab = m_EditorView.get_current_tab();
            if (!tab || !tab->text_buffer) {
                logMessage(_("[Voice] Kein aktiver Editor-Tab für Diktat.\n"));
                return;
            }

            m_VoiceEngine->set_transcription_callback([this, tab](const std::string& text) {
                Glib::signal_idle().connect([this, tab, text]() {
                    std::string lowerText = text;
                    std::transform(lowerText.begin(), lowerText.end(), lowerText.begin(), ::tolower);
                    if (lowerText.find("bericht") != std::string::npos || lowerText.find("rote fahne") != std::string::npos) {
                        on_red_flag_clicked();
                        return false;
                    }

                    auto cur_tab = m_EditorView.get_current_tab();
                    if (cur_tab && cur_tab == tab && cur_tab->text_buffer) {
                        cur_tab->text_buffer->insert_at_cursor(text + " ");
                    }
                    return false;
                });
            });

            m_VoiceEngine->start_listening();
            m_BtnMic.add_css_class("workflow-running");
            m_BtnMic.set_tooltip_text(_("Mikrofon-Diktat beenden (Sprachaufnahme läuft...)"));
            logMessage(_("[Voice] Diktat im Editor gestartet...\n"));
        }
    });
    m_Toolbar.append(m_BtnMic);

    m_BtnSpeaker.set_visible(m_VoiceSystemEnabled);
    m_BtnSpeaker.set_has_frame(false);
    m_BtnSpeaker.set_tooltip_text(_("Markierten Quelltext oder ab Cursorposition vorlesen"));
    m_BtnSpeaker.signal_clicked().connect([this]() {
        on_voice_read_selection();
    });
    m_Toolbar.append(m_BtnSpeaker);

    m_MainBox.append(m_Toolbar);

    m_MainBox.append(m_RightPaned);
    m_RightPaned.set_orientation(Gtk::Orientation::VERTICAL);
    m_RightPaned.set_vexpand(true);
    m_RightPaned.set_hexpand(true);

    m_RightPaned.set_start_child(m_HorizontalPaned);
    m_HorizontalPaned.set_vexpand(true);
    m_HorizontalPaned.set_hexpand(true);

    // Linke Leiste: Notebook mit Projekt-Dateibaum und Git-Panel
    m_LeftNotebook.set_vexpand(true);
    m_LeftNotebook.set_hexpand(true);

    m_FileExplorer.set_vexpand(true);
    auto lblFiles = Gtk::manage(new Gtk::Label(_("Dateien")));
    lblFiles->set_tooltip_text(_("Projekt-Dateibaum und Dateiverwaltung"));
    m_LeftNotebook.append_page(m_FileExplorer, *lblFiles);

    m_GitPanel.set_vexpand(true);
    auto lblGit = Gtk::manage(new Gtk::Label(_("Git")));
    lblGit->set_tooltip_text(_("Git-Versionskontrolle: Staging, Commits, Branches und Remote-Synchronisation (Strg+Alt+G)"));
    m_LeftNotebook.append_page(m_GitPanel, *lblGit);

    m_FileExplorer.set_on_file_selected([this](const std::string& filepath) {
        open_file_with_appropriate_viewer(filepath);
    });

    m_FileExplorer.set_on_diff_requested([this](const std::string& filepath) {
        show_git_diff_for_file(filepath, false);
    });

    m_GitPanel.signal_file_selected().connect([this](const std::string& filepath, bool staged) {
        show_git_diff_for_file(filepath, staged);
    });

    m_GitPanel.signal_git_changed().connect([this]() {
        Glib::signal_idle().connect_once([this]() {
            m_FileExplorer.refresh_tree();
            updateGitBranchStatus();

            auto current_tab = m_EditorView.get_current_tab();
            std::string active_path = current_tab ? current_tab->filepath : "";

            auto open_buffers = m_EditorView.get_open_buffers();
            for (const auto& [filepath, _] : open_buffers) {
                if (std::filesystem::exists(filepath)) {
                    m_EditorView.open_file(filepath);
                }
            }

            if (!active_path.empty() && std::filesystem::exists(active_path)) {
                m_EditorView.open_file(active_path);
            }
        });
    });

    m_BtnOrchestrator.signal_clicked().connect([this]() {
        m_ActiveWorkflowButton = &m_BtnOrchestrator;
        m_WorkflowController->toggleOrchestrator();
    });
    m_BtnLoop.signal_clicked().connect([this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig config;
        config.load(iniPath.string());        
        m_ActiveWorkflowButton = &m_BtnLoop;
        m_WorkflowController->runWorkflowAgent("Loop", config.get("Commands", "WorkflowLoop", "./ai_orchestrator loop"));
    });
    m_BtnManager.signal_clicked().connect([this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig config;
        config.load(iniPath.string());        
        m_ActiveWorkflowButton = &m_BtnManager;
        m_WorkflowController->runWorkflowAgent("Architect", config.get("Commands", "WorkflowArchitect", "./ai_orchestrator manager"));
    });
    m_BtnDeveloper.signal_clicked().connect([this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig config;
        config.load(iniPath.string());        
        m_ActiveWorkflowButton = &m_BtnDeveloper;
        m_WorkflowController->runWorkflowAgent("Developer", config.get("Commands", "WorkflowDeveloper", "./ai_orchestrator developer"));
    });
    m_BtnTester.signal_clicked().connect([this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig config;
        config.load(iniPath.string());        
        m_ActiveWorkflowButton = &m_BtnTester;
        m_WorkflowController->runWorkflowAgent("Tester", config.get("Commands", "WorkflowTester", "./ai_orchestrator tester"));
    });
    m_BtnDoc.signal_clicked().connect([this]() {
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig config;
        config.load(iniPath.string());        
        m_ActiveWorkflowButton = &m_BtnDoc;
        m_WorkflowController->runWorkflowAgent("Documenter", config.get("Commands", "WorkflowDocumenter", "./ai_orchestrator doc"));
    });

    m_HorizontalPaned.set_start_child(m_LeftNotebook);

    m_EditorChatPaned.set_start_child(m_EditorView);
    m_EditorChatPaned.set_end_child(m_ChatView);
    m_EditorChatPaned.set_vexpand(true);
    m_EditorChatPaned.set_hexpand(true);
    m_ChatView.set_visible(false);

    m_ChatView.set_context_provider([this]() -> std::string {
        auto tab = m_EditorView.get_current_tab();
        return (tab && tab->text_buffer) ? tab->text_buffer->get_text() : "";
    });

    m_ChatView.set_active_filepath_provider([this]() -> std::string {
        auto tab = m_EditorView.get_current_tab();
        return tab ? tab->filepath : "";
    });

    m_ChatView.set_file_reloader([this](const std::string& filepath) {
        m_EditorView.open_file(filepath);
        logMessage(Glib::ustring::compose(_("[*] Editor für Datei neu geladen: %1\n"), filepath));
        m_FileExplorer.refresh_tree();
        m_GitPanel.refresh();
        updateGitBranchStatus();
    });

    m_ChatView.set_code_inserter([this](const std::string& code) {
        auto tab = m_EditorView.get_current_tab();
        if (tab && tab->text_buffer) {
            tab->text_buffer->insert_at_cursor(code);
            logMessage(_("[*] KI-Code-Vorschlag in aktiven Editor übernommen.\n"));
        }
    });

    m_EditorFrame.set_child(m_EditorChatPaned);
    m_EditorFrame.set_hexpand(true);
    m_EditorFrame.set_vexpand(true);
    m_HorizontalPaned.set_end_child(m_EditorFrame);

    m_LogTextView.set_editable(false);
    m_LogTextView.set_monospace(true);
    m_LogTextView.set_tooltip_text(_("Live-Protokoll der Workstation und Agenten-Aktivitäten"));
    m_LogScrolledWindow.set_child(m_LogTextView);
    m_LogScrolledWindow.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    m_LogFrame.set_child(m_LogScrolledWindow);
    m_LogFrame.set_tooltip_text(_("Live-Protokoll der Workstation und Agenten-Aktivitäten"));
    m_LogFrame.set_size_request(-1, 150);
    m_RightPaned.set_end_child(m_LogFrame);

    auto logBuffer = m_LogTextView.get_buffer();
    logBuffer->set_text(_("[*] AI Engineering Workstation erfolgreich gestartet.\n[*] Warte auf Aktionen...\n"));

    logBuffer->signal_changed().connect([this]() {
        Glib::signal_idle().connect([this]() {
            auto vadj = m_LogScrolledWindow.get_vadjustment();
            if (vadj) {
                vadj->set_value(vadj->get_upper());
            }
            return false;
        });
    });

    m_EditorView.signal_tabs_changed().connect([this](bool hasTabs) {
        updateMenuSensitivites(hasTabs);
        if (!m_TooltipsEnabled) {
            applyTooltipsState(false);
        }
    });
    updateMenuSensitivites(false);
    updateWorkflowButtons(false);
    applyTooltipsState(m_TooltipsEnabled);
}

void MainWindow::updateGitBranchStatus() {
    std::string currentProject = m_ProjectManager.getCurrentProjectPath();
    m_GitController.setRepoPath(currentProject);

    if (!m_GitController.isGitRepo()) {
        m_BtnGitBranch.set_label(_("⎇ (kein Git)"));
        m_BtnGitBranch.set_tooltip_text(_("Projektverzeichnis ist kein Git-Repository (Klicken zum Überprüfen)"));
        m_BtnGitBranch.set_sensitive(false);
        m_BtnGitBranch.remove_css_class("git-dirty");
        m_BtnGitBranch.remove_css_class("git-clean");
        if (m_ActionManager) {
            m_ActionManager->updateGitSensitivities(false, false, false);
        }
        if (!m_TooltipsEnabled) {
            m_BtnGitBranch.set_has_tooltip(false);
        }
        return;
    }

    m_BtnGitBranch.set_sensitive(true);
    auto status = m_GitController.getStatus();

    std::string branchName = status.current_branch.empty() ? "HEAD" : status.current_branch;
    std::string labelText = "⎇ " + branchName;

    if (status.ahead > 0 || status.behind > 0) {
        labelText += " [";
        if (status.ahead > 0) labelText += "↑" + std::to_string(status.ahead);
        if (status.behind > 0) {
            if (status.ahead > 0) labelText += " ";
            labelText += "↓" + std::to_string(status.behind);
        }
        labelText += "]";
    }

    if (!status.is_clean()) {
        labelText += " * (" + std::to_string(status.files.size()) + ")";
        m_BtnGitBranch.add_css_class("git-dirty");
        m_BtnGitBranch.remove_css_class("git-clean");
    } else {
        m_BtnGitBranch.remove_css_class("git-dirty");
        m_BtnGitBranch.add_css_class("git-clean");
    }

    m_BtnGitBranch.set_label(labelText);

    Glib::ustring tooltip = Glib::ustring::compose(_("Git-Repository: %1\nBranch: %2"), currentProject, branchName);
    if (!status.upstream_branch.empty()) {
        tooltip += Glib::ustring::compose(_("\nUpstream: %1"), status.upstream_branch);
    }
    if (status.ahead > 0 || status.behind > 0) {
        tooltip += Glib::ustring::compose(_("\nAhead: %1, Behind: %2"), status.ahead, status.behind);
    }
    if (status.is_clean()) {
        tooltip += _("\nStatus: Sauber");
    } else {
        tooltip += Glib::ustring::compose(
            _("\nStatus: %1 modifizierte/ungetrackte Datei(en)"), status.files.size());
    }
    tooltip += _("\n(Klicken zum Öffnen des Git-Panels | Strg+Alt+G)");
    m_BtnGitBranch.set_tooltip_text(tooltip);
    if (!m_TooltipsEnabled) {
        m_BtnGitBranch.set_has_tooltip(false);
    }

    bool hasStaged = false;
    for (const auto& f : status.files) {
        if (f.staged) {
            hasStaged = true;
            break;
        }
    }

    if (m_ActionManager) {
        m_ActionManager->updateGitSensitivities(true, hasStaged, !status.is_clean());
    }
}

void MainWindow::on_toggle_chat() {
    bool active = m_BtnToggleChat.get_active();
    m_ChatView.set_visible(active);
    m_BtnToggleChat.set_tooltip_text(
        active ? _("KI-Chat-Bereich ausblenden") : _("KI-Chat-Bereich einblenden"));
    if (!m_TooltipsEnabled) {
        m_BtnToggleChat.set_has_tooltip(false);
    }
    logMessage(active ? _("[*] KI-Chat-Fenster geöffnet.\n") : _("[*] KI-Chat-Fenster geschlossen.\n"));
}

void MainWindow::on_red_flag_clicked() {
    std::string projectDir = m_ProjectManager.getCurrentProjectPath();
    if (!Orchestrator::hasActiveRedFlag(projectDir)) {
        return;
    }

    auto report = Orchestrator::loadRedFlagReport(projectDir);

    m_BtnToggleChat.set_active(true);
    m_BtnToggleChat.set_tooltip_text(_("KI-Chat-Bereich ausblenden"));
    if (!m_TooltipsEnabled) {
        m_BtnToggleChat.set_has_tooltip(false);
    }
    m_ChatView.set_visible(true);
    m_ChatView.show_red_flag_report(report);

    if (m_VoiceSystemEnabled && m_VoiceEngine) {
        std::string speech = Glib::ustring::compose(
            _("Data meldet eine rote Fahne in Schritt %1. %2. Bitte wähle eine Option im Chat."),
            report.stepId, report.stopReason);
        m_VoiceEngine->speak(speech);
    }
}

void MainWindow::on_file_open() {
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(_("Öffnen...\tCtrl+O"));
    try {
        auto current_dir = Gio::File::create_for_path(std::filesystem::current_path().string());
        dialog->set_initial_folder(current_dir);
    } catch (...) {}

    dialog->open(*this, [this, dialog](const Glib::RefPtr<Gio::AsyncResult>& result) {
        try {
            auto file = dialog->open_finish(result);
            if (file) {
                open_file_with_appropriate_viewer(file->get_path());
            }
        } catch (...) {}
    });
}

void MainWindow::on_tool_undo() {
    std::string projectDir = m_ProjectManager.getCurrentProjectPath();
    auto dialog = new gui::dialogs::UndoDialog(*this, projectDir, [this](const std::string& selected_ts, size_t trashed_count) {
        logMessage(Glib::ustring::compose(
            _("[*] Rollback auf Sicherungspunkt %1 erfolgreich ausgeführt. %2 neuere Sicherung(en) in den Papierkorb verschoben.\n"),
            selected_ts, trashed_count));
        m_FileExplorer.refresh_tree();
        m_GitPanel.refresh();
        updateToolSensitivities();
        updateGitBranchStatus();

        auto open_buffers = m_EditorView.get_open_buffers();
        for (const auto& [filepath, _] : open_buffers) {
            if (std::filesystem::exists(filepath)) {
                m_EditorView.open_file(filepath);
            }
        }
    });
    dialog->signal_close_request().connect([dialog]() {
        delete dialog;
        return false;
    }, false);
    dialog->present();
    if (!m_TooltipsEnabled) {
        applyTooltipsState(false);
        Glib::signal_idle().connect_once([this]() { applyTooltipsState(false); });
    }
}

void MainWindow::on_tool_baseline() {
    auto dialog = new gui::dialogs::BaselineDialog(*this, [this](const std::string& baseline_name) {
        std::string projectDir = m_ProjectManager.getCurrentProjectPath();
        IniConfig config;
        AgentExecutor executor(projectDir, config);
        std::string identifier = executor.createBaseline(baseline_name);
        logMessage(Glib::ustring::compose(
            _("[*] Baseline '%1' erfolgreich erstellt (Rollback-Segment: %2).\n"),
            baseline_name, identifier));
    });
    dialog->signal_close_request().connect([dialog]() {
        delete dialog;
        return false;
    }, false);
    dialog->present();
    if (!m_TooltipsEnabled) {
        applyTooltipsState(false);
        Glib::signal_idle().connect_once([this]() { applyTooltipsState(false); });
    }
}

void MainWindow::on_select_audio_device() {
    auto dialog = new gui::dialogs::AudioDeviceDialog(*this, [this](const std::string&, const std::string& display_name) {
        logMessage(Glib::ustring::compose(_("[Voice] Ausgabegerät gewechselt auf: %1\n"), display_name));
    });
    dialog->signal_close_request().connect([dialog]() { delete dialog; return false; }, false);
    dialog->present();
    if (!m_TooltipsEnabled) {
        applyTooltipsState(false);
        Glib::signal_idle().connect_once([this]() { applyTooltipsState(false); });
    }
}

void MainWindow::on_help_workflow() {
    auto dialog_alive = std::make_shared<bool>(true);
    auto dialog = new gui::dialogs::WorkflowDialog(*this, [this]() {
        logMessage(_("[*] Einstellungen aktualisiert.\n"));
        m_ChatView.update_llama_settings();
        updateWorkflowButtons(m_WorkflowController->isRunning());
    }, m_TooltipsEnabled);

    dialog->signal_close_request().connect([dialog, dialog_alive]() {
        *dialog_alive = false;
        delete dialog;
        return false;
    }, false);

    dialog->present();
    dialog->applyTooltipsState(m_TooltipsEnabled);

    if (!m_TooltipsEnabled) {
        applyTooltipsState(false);
        auto alive = m_AliveFlag;
        Glib::signal_idle().connect_once([this, alive, dialog, dialog_alive]() {
            if (!alive || !*alive) return;
            if (dialog_alive && *dialog_alive) {
                dialog->applyTooltipsState(false);
            }
            applyTooltipsState(false);
        });
    }
}

void MainWindow::updateMenuSensitivites(bool hasTabs) {
    if (m_ActionManager) {
        m_ActionManager->updateMenuSensitivities(hasTabs);
    }
}

void MainWindow::updateToolSensitivities() {
    std::filesystem::path mf1 = std::filesystem::current_path() / "Makefile";
    std::filesystem::path mf2 = std::filesystem::current_path() / "makefile";
    bool has_makefile = std::filesystem::exists(mf1) || std::filesystem::exists(mf2);

    bool has_dbg_target = false;
    bool has_run_target = false;
    bool has_rundbg_target = false;

    if (has_makefile) {
        std::filesystem::path mf_path = std::filesystem::exists(mf1) ? mf1 : mf2;
        std::ifstream file(mf_path);
        std::string line;
        while (std::getline(file, line)) {
            if (line.rfind("dbg:", 0) == 0 || line.find("\ndbg:") != std::string::npos) has_dbg_target = true;
            if (line.rfind("run:", 0) == 0 || line.find("\nrun:") != std::string::npos) has_run_target = true;
            if (line.rfind("run-dbg:", 0) == 0 || line.find("\nrun-dbg:") != std::string::npos) has_rundbg_target = true;
        }
    }

    if (m_ActionManager) {
        m_ActionManager->updateToolSensitivities(has_makefile, has_dbg_target, has_run_target, has_rundbg_target);
    }
}

void MainWindow::open_file_with_appropriate_viewer(const std::string& filepath) {
    bool is_external = false;

    if (filepath.length() >= 4) {
        std::string ext4 = filepath.substr(filepath.length() - 4);
        if (ext4 == ".pdf" || ext4 == ".PDF" || ext4 == ".doc" || ext4 == ".DOC" ||
            ext4 == ".png" || ext4 == ".PNG" || ext4 == ".jpg" || ext4 == ".JPG" ||
            ext4 == ".zip" || ext4 == ".tar") {
            is_external = true;
        }
    }
    if (filepath.length() >= 5) {
        std::string ext5 = filepath.substr(filepath.length() - 5);
        if (ext5 == ".docx" || ext5 == ".DOCX") {
            is_external = true;
        }
    }

    if (is_external) {
        logMessage(Glib::ustring::compose(_("[*] Starte externen Viewer für: %1\n"), filepath));
        std::string cmd = "xdg-open \"" + filepath + "\" &";
        std::system(cmd.c_str());
    } else {
        if (std::filesystem::exists(filepath)) {
            m_EditorView.open_file(filepath);
            logMessage(Glib::ustring::compose(_("[*] Datei im Editor geöffnet: %1\n"), filepath));
        } else {
            logMessage(Glib::ustring::compose(_("[!] Datei existiert nicht: %1\n"), filepath));
        }
    }
}

void MainWindow::show_git_diff_for_file(const std::string& filepath, bool staged) {
    std::string repoPath = m_ProjectManager.getCurrentProjectPath();
    m_GitController.setRepoPath(repoPath);

    if (!m_GitController.isGitRepo()) {
        logMessage(Glib::ustring::compose(_("[Git] Verzeichnis ist kein Git-Repository: %1\n"), repoPath));
        return;
    }

    std::string relPath = filepath;
    try {
        if (std::filesystem::path(filepath).is_absolute()) {
            relPath = std::filesystem::relative(filepath, repoPath).string();
        }
    } catch (...) {
        relPath = filepath;
    }

    if (relPath.rfind("..", 0) == 0) {
        logMessage(Glib::ustring::compose(_("[Git] Datei liegt außerhalb des Repositories: %1\n"), filepath));
        return;
    }

    std::string diffText = m_GitController.getRawDiff(relPath, staged);
    if (diffText.empty() && !staged) {
        diffText = m_GitController.getRawDiff(relPath, true);
    }

    if (diffText.empty()) {
        diffText = Glib::ustring::compose(_("--- Keine ungespeicherten oder gestagten Änderungen für '%1' ---\n"), relPath);
    }

    logMessage(Glib::ustring::compose(_("[Git] Diff angezeigt für: %1\n"), relPath));
    m_EditorView.show_diff(relPath, diffText);
}

void MainWindow::on_project_new() {
    m_EditorView.close_all_tabs_with_prompt([this](bool should_close) {
        if (!should_close) return;

        auto dialog = Gtk::FileDialog::create();
        dialog->set_title(_("Projektverzeichnis auswählen oder erstellen"));

        try {
            auto current_dir = Gio::File::create_for_path(std::filesystem::current_path().string());
            dialog->set_initial_folder(current_dir);
        } catch (...) {}

        dialog->select_folder(*this, [this, dialog](const Glib::RefPtr<Gio::AsyncResult>& result) {
            try {
                auto folder = dialog->select_folder_finish(result);
                if (folder) {
                    std::string projectPath = folder->get_path();
                    if (m_ProjectManager.switchProject(projectPath)) {
                        m_GitController.setRepoPath(projectPath);
                        m_GitPanel.set_repo_path(projectPath);
                        m_FileExplorer.set_root_path(projectPath);
                        m_EditorView.set_project_root(projectPath);
                        m_ChatView.set_project_dir(projectPath);
                        m_ChatView.set_voice_enabled(m_VoiceSystemEnabled, m_VoiceEngine.get());

                        // Tooltip-Einstellung des gewechselten Projekts laden
                        std::filesystem::path pIni = std::filesystem::path(projectPath) / "projekt.ini";
                        if (std::filesystem::exists(pIni)) {
                            IniConfig pCfg;
                            if (pCfg.load(pIni.string())) {
                                m_TooltipsEnabled = pCfg.get("General", "EnableTooltips", m_TooltipsEnabled);
                                if (m_ActionManager) {
                                    m_ActionManager->setTooltipsEnabled(m_TooltipsEnabled);
                                }
                            }
                        }

                        updateToolSensitivities();
                        updateGitBranchStatus();
                        updateWorkflowButtons(m_WorkflowController->isRunning());
                        applyTooltipsState(m_TooltipsEnabled);

                        m_EditorView.open_file(m_ProjectManager.getRequirementsPath());
                    }
                }
            } catch (const Glib::Error& err) {
                logMessage(Glib::ustring::compose(_("[!] Projektauswahl abgebrochen: %1\n"), std::string(err.what())));
            }
        });
    });
}

void MainWindow::on_project_switch() {
    m_EditorView.close_all_tabs_with_prompt([this](bool should_close) {
        if (!should_close) return;

        auto dialog = Gtk::FileDialog::create();
        dialog->set_title(_("Bestehendes Projektverzeichnis auswählen"));

        try {
            auto current_dir = Gio::File::create_for_path(std::filesystem::current_path().string());
            dialog->set_initial_folder(current_dir);
        } catch (...) {}

        dialog->select_folder(*this, [this, dialog](const Glib::RefPtr<Gio::AsyncResult>& result) {
            try {
                auto folder = dialog->select_folder_finish(result);
                if (folder) {
                    std::string projectPath = folder->get_path();
                    if (m_ProjectManager.switchProject(projectPath)) {
                        m_GitController.setRepoPath(projectPath);
                        m_GitPanel.set_repo_path(projectPath);
                        m_FileExplorer.set_root_path(projectPath);
                        m_EditorView.set_project_root(projectPath);
                        m_ChatView.set_project_dir(projectPath);

                        // Tooltip-Einstellung des gewechselten Projekts laden
                        std::filesystem::path pIni = std::filesystem::path(projectPath) / "projekt.ini";
                        if (std::filesystem::exists(pIni)) {
                            IniConfig pCfg;
                            if (pCfg.load(pIni.string())) {
                                m_TooltipsEnabled = pCfg.get("General", "EnableTooltips", m_TooltipsEnabled);
                                if (m_ActionManager) {
                                    m_ActionManager->setTooltipsEnabled(m_TooltipsEnabled);
                                }
                            }
                        }

                        updateToolSensitivities();
                        updateGitBranchStatus();
                        updateWorkflowButtons(m_WorkflowController->isRunning());
                        applyTooltipsState(m_TooltipsEnabled);
                    }
                }
            } catch (const Glib::Error& err) {
                logMessage(Glib::ustring::compose(_("[!] Projektwechsel abgebrochen: %1\n"), std::string(err.what())));
            }
        });
    });
}

void MainWindow::on_project_edit_requirements() {
    std::string reqPath = m_ProjectManager.getRequirementsPath();
    if (!std::filesystem::exists(reqPath)) {
        m_ProjectManager.initProjectStructure();
    }
    logMessage(Glib::ustring::compose(_("[*] Öffne Anforderungsdatei: %1\n"), reqPath));
    m_EditorView.open_file(reqPath);
}

void MainWindow::on_artifact_open(const std::string& artkey, const std::string& defaultPath) {
    std::string filepath = m_ProjectManager.getArtifactPath(artkey, defaultPath);
    open_file_with_appropriate_viewer(filepath);
}

bool MainWindow::checkOrchestratorStatus() {
    bool isRunning = m_WorkflowController->isRunning();
    updateWorkflowButtons(isRunning);

    bool redFlag = Orchestrator::hasActiveRedFlag(m_ProjectManager.getCurrentProjectPath());
    m_BtnRedFlag.set_visible(redFlag);
    if (redFlag) {
        m_BtnRedFlag.add_css_class("red-flag-button");
        m_BtnRedFlag.set_tooltip_text(_("🚩 Rote Fahne aktiv: Data benötigt Rücksprache! Klicken, um Lagebericht im Chat zu öffnen"));
    } else {
        m_BtnRedFlag.remove_css_class("red-flag-button");
        m_BtnRedFlag.set_tooltip_text(_("Keine Rote Fahne aktiv"));
    }

    if (!m_TooltipsEnabled) {
        m_BtnRedFlag.set_has_tooltip(false);
    }

    if (++m_GitCheckCounter % 4 == 0) {
        updateGitBranchStatus();
    }

    if (!m_TooltipsEnabled) {
        applyTooltipsState(false);
    }

    return true;
}

void MainWindow::updateWorkflowButtons(bool isRunning) {
    auto iniPath = ConfigManager::getConfigFile();
    IniConfig config;
    config.load(iniPath.string());

    std::string artReq = config.get("Commands", "ArtRequirements", "docs/requirements.txt");
    std::string artTask = config.get("Commands", "ArtTask", "docs/newtask.txt");
    std::string artMgr = config.get("Commands", "ArtManager", "docs/manager_concept.md");
    std::string artDev = config.get("Commands", "ArtDeveloper", "docs/developer_concept.md");
    std::string artTest = config.get("Commands", "ArtTest", "docs/test_concept.md");
    std::string artDoc = config.get("Commands", "ArtDoc", "docs/documentation.pdf");

    if (isRunning) {
        m_BtnOrchestrator.set_label(_("Aufgabe stoppen"));
        m_BtnOrchestrator.set_tooltip_text(_("Laufenden Orchestrator-Workflow stoppen und abbrechen"));
        m_BtnOrchestrator.set_sensitive(true);
        m_BtnManager.set_sensitive(false);
        m_BtnManager.set_tooltip_text(_("Architekt (inaktiv: Workflow läuft bereits)"));
        m_BtnDeveloper.set_sensitive(false);
        m_BtnDeveloper.set_tooltip_text(_("Developer (inaktiv: Workflow läuft bereits)"));
        m_BtnTester.set_sensitive(false);
        m_BtnTester.set_tooltip_text(_("Tester (inaktiv: Workflow läuft bereits)"));
        m_BtnDoc.set_sensitive(false);
        m_BtnDoc.set_tooltip_text(_("Dokumenter (inaktiv: Workflow läuft bereits)"));
        m_BtnLoop.set_sensitive(false);
        m_BtnLoop.set_tooltip_text(_("Loop (inaktiv: Workflow läuft bereits)"));
    } else {
        m_BtnOrchestrator.set_label(_("Aufgabe starten"));
        m_BtnOrchestrator.set_tooltip_text(
            Glib::ustring::compose(
                _("Einzelaufgabe ausführen\n• Input:  %1, Quellcode (src/, include/)\n• Output: Modifizierter Quellcode, Backup (.orchestrator/bck/)"),
                artTask
            )
        );
        m_BtnOrchestrator.set_sensitive(true);

        m_BtnManager.set_label(_("Architekt"));
        m_BtnManager.set_sensitive(true);
        m_BtnManager.set_tooltip_text(
            Glib::ustring::compose(
                _("Architektur- & Etappenplanung\n• Input:  %1\n• Output: %2"),
                artReq, artMgr
            )
        );

        m_BtnDeveloper.set_label(_("Developer"));
        m_BtnDeveloper.set_sensitive(true);
        m_BtnDeveloper.set_tooltip_text(
            Glib::ustring::compose(
                _("C++ Implementierung der Architektur\n• Input:  %1, bestehender Quellcode\n• Output: Quellcode (src/, include/), %2"),
                artMgr, artDev
            )
        );

        m_BtnTester.set_label(_("Tester"));
        m_BtnTester.set_sensitive(true);
        m_BtnTester.set_tooltip_text(
            Glib::ustring::compose(
                _("Qualitätssicherung & Sicherheitsaudit\n• Input:  Quellcode (src/, include/), Makefile\n• Output: %1"),
                artTest
            )
        );

        m_BtnDoc.set_label(_("Dokumenter"));
        m_BtnDoc.set_sensitive(true);
        m_BtnDoc.set_tooltip_text(
            Glib::ustring::compose(
                _("Technische Projektdokumentation\n• Input:  %1, %2, %3, Quellcode\n• Output: %4"),
                artMgr, artDev, artTest, artDoc
            )
        );

        m_BtnLoop.set_label(_("Autonomer Loop"));
        m_BtnLoop.set_sensitive(true);
        m_BtnLoop.set_tooltip_text(
            Glib::ustring::compose(
                _("Autonomer Entwicklungs- & Reparaturzyklus\n• Input:  %1, %2, bestehender Quellcode\n• Output: Validierter Quellcode, %3, %4, %5"),
                artTask, artMgr, artDev, artTest, artDoc
            )
        );
    }
    if (m_ActionManager) {
        m_ActionManager->updateWorkflowSensitivities(isRunning);
    }

    if (!m_TooltipsEnabled) {
        applyTooltipsState(false);
    }

    m_BtnOrchestrator.remove_css_class("workflow-running");
    m_BtnManager.remove_css_class("workflow-running");
    m_BtnDeveloper.remove_css_class("workflow-running");
    m_BtnTester.remove_css_class("workflow-running");
    m_BtnDoc.remove_css_class("workflow-running");
    m_BtnLoop.remove_css_class("workflow-running");

    if (isRunning) {
        if (m_ActiveWorkflowButton) {
            m_ActiveWorkflowButton->add_css_class("workflow-running");
        }
    } else {
        m_ActiveWorkflowButton = nullptr;
    }
}

void MainWindow::on_file_save_as() {
    auto current_tab = m_EditorView.get_current_tab();
    if (!current_tab) {
        logMessage(_("[!] Keine aktive Datei zum Speichern gefunden.\n"));
        return;
    }

    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(_("Speichern unter...\tCtrl+Shift+S"));
    try {
        auto current_dir = Gio::File::create_for_path(std::filesystem::current_path().string());
        dialog->set_initial_folder(current_dir);
    } catch (...) {}

    dialog->save(*this, [this, dialog, current_tab](const Glib::RefPtr<Gio::AsyncResult>& result) {
        try {
            auto file = dialog->save_finish(result);
            if (file) {
                std::string filePath = file->get_path();
                if (current_tab->text_buffer) {
                    std::string content = current_tab->text_buffer->get_text();
                    std::ofstream outFile(filePath);
                    if (outFile.is_open()) {
                        outFile << content;
                        outFile.close();
                        m_EditorView.save_as_current_file(filePath);
                        logMessage(Glib::ustring::compose(_("[*] Datei erfolgreich gespeichert unter: %1\n"), filePath));
                        m_FileExplorer.refresh_tree();
                        m_GitPanel.refresh();
                        updateGitBranchStatus();
                    } else {
                        logMessage(Glib::ustring::compose(_("[!] Fehler beim Schreiben der Datei: %1\n"), filePath));
                    }
                }
            }
        } catch (const Glib::Error& err) {
            logMessage(Glib::ustring::compose(_("[!] Speichern unter abgebrochen: %1\n"), std::string(err.what())));
        }
    });
}

void MainWindow::on_menu_file_print() {
    m_EditorView.print_document();
}

void MainWindow::on_voice_read_selection() {
    auto tab = m_EditorView.get_current_tab();
    if (!tab || !tab->text_buffer) {
        logMessage(_("[Voice] Kein aktiver Editor-Tab zum Vorlesen.\n"));
        return;
    }

    if (!m_VoiceEngine) {
        return;
    }

    auto text_buffer = tab->text_buffer;
    Gtk::TextIter start, end;
    std::string text_to_speak;

    if (text_buffer->get_selection_bounds(start, end)) {
        text_to_speak = text_buffer->get_text(start, end, false);
    } else {
        auto cursor_iter = text_buffer->get_iter_at_mark(text_buffer->get_insert());
        auto end_iter = text_buffer->end();
        text_to_speak = text_buffer->get_text(cursor_iter, end_iter, false);
    }

    if (!text_to_speak.empty()) {
        std::thread([this, text_to_speak]() {
            m_VoiceEngine->speak(text_to_speak);
        }).detach();
    }
}

void MainWindow::on_voice_dictate_at_cursor() {
    auto tab = m_EditorView.get_current_tab();
    if (!tab || !tab->text_buffer) {
        logMessage(_("[Voice] Kein aktiver Editor-Tab für Diktat.\n"));
        return;
    }

    if (!m_VoiceEngine) {
        logMessage(_("[Voice] VoiceEngine nicht initialisiert.\n"));
        return;
    }

    logMessage(_("[Voice] Diktat im Editor gestartet... Sprich jetzt.\n"));

    m_VoiceEngine->set_transcription_callback([this, tab](const std::string& text) {
        Glib::signal_idle().connect([this, tab, text]() {
            auto cur_tab = m_EditorView.get_current_tab();
            if (cur_tab && cur_tab == tab && cur_tab->text_buffer) {
                cur_tab->text_buffer->insert_at_cursor(text + " ");
            }
            return false;
        });
    });

    m_VoiceEngine->start_listening();
}
