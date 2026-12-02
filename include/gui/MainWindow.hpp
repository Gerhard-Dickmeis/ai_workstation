#pragma once

#include <gtkmm.h>
#include <giomm.h>
#include <memory>
#include <string>

#include "gui/EditorView.hpp"
#include "gui/ChatView.hpp"
#include "gui/FileExplorer.hpp"
#include "gui/GitPanel.hpp"
#include "gui/ActionManager.hpp"
#include "voice/VoiceEngine.hpp"
#include "core/ProjectManager.hpp"
#include "core/WorkflowController.hpp"
#include "core/GitController.hpp"
#include "core/LogManager.h"

class MainWindow : public Gtk::Window {
public:
    MainWindow();
    ~MainWindow() override;

protected:
    bool on_close_request() override;

private:
    void setupUI();
    void updateMenuSensitivites(bool hasTabs);
    void updateToolSensitivities();
    void updateWorkflowButtons(bool isRunning);
    void updateGitBranchStatus();
    bool checkOrchestratorStatus();

    void on_toggle_chat();
    void on_red_flag_clicked();
    void on_file_open();
    void on_file_save_as();
    void on_menu_file_print();
    void on_project_new();
    void on_project_switch();
    void on_project_edit_requirements();
    void on_artifact_open(const std::string& artkey, const std::string& defaultPath);
    void open_file_with_appropriate_viewer(const std::string& filepath);
    void show_git_diff_for_file(const std::string& filepath, bool staged = false);

    void on_tool_undo();
    void on_tool_baseline();
    void on_select_audio_device();
    void on_voice_read_selection();
    void on_voice_dictate_at_cursor();

    void logMessage(const std::string& message);

    bool m_Initializing{true};
    std::shared_ptr<bool> m_AliveFlag{std::make_shared<bool>(true)};

    // Controller & Manager
    core::ProjectManager m_ProjectManager;
    std::unique_ptr<core::WorkflowController> m_WorkflowController;
    std::unique_ptr<gui::ActionManager> m_ActionManager;
    core::GitController m_GitController;

    // UI-Elemente
    Gtk::Box m_MainBox;
    Gtk::Box m_Toolbar;
    Gtk::PopoverMenuBar* m_MenuBar{nullptr};

    Gtk::Paned m_RightPaned;
    Gtk::Paned m_HorizontalPaned;
    Gtk::Paned m_EditorChatPaned;
    Gtk::Frame m_EditorFrame;

    Gtk::Notebook m_LeftNotebook;
    FileExplorer m_FileExplorer;
    gui::GitPanel m_GitPanel;
    EditorView m_EditorView;
    ChatView m_ChatView;

    Gtk::Frame m_LogFrame;
    Gtk::ScrolledWindow m_LogScrolledWindow;
    Gtk::TextView m_LogTextView;

    Gtk::Button m_BtnOrchestrator{"Aufgabe starten"};
    Gtk::Button m_BtnManager{"Architekt"};
    Gtk::Button m_BtnDeveloper{"Developer"};
    Gtk::Button m_BtnTester{"Tester"};
    Gtk::Button m_BtnDoc{"Dokumenter"};
    Gtk::Button m_BtnLoop{"Loop"};
    Gtk::Button m_BtnRedFlag{"🚩 Rote Fahne: Data benötigt Rücksprache"};
    Gtk::ToggleButton m_BtnToggleChat{"KI-Chat"};
    Gtk::Button m_BtnGitBranch{"⎇ (kein Git)"};
    Gtk::Button m_BtnMic{"🎤"};
    Gtk::Button m_BtnSpeaker{"🔊"};

    Gtk::Button* m_ActiveWorkflowButton{nullptr};
    sigc::connection m_StatusConnection;
    int m_GitCheckCounter{0};

    bool m_VoiceSystemEnabled{false};
    std::unique_ptr<ai::voice::VoiceEngine> m_VoiceEngine;
};
