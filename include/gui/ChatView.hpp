#pragma once

#include <gtkmm.h>
#include <string>
#include <vector>
#include <functional>
#include <filesystem>
#include "core/AgentExecutor.hpp"
#include "core/RoleManager.h"
#include "core/GeminiClient.hpp"
#include "core/Orchestrator.hpp"
#include "voice/VoiceEngine.hpp"

class ChatView : public Gtk::Box {
public:
    ChatView();
    virtual ~ChatView() = default;

    void set_project_dir(const std::string& dir);
    void set_code_inserter(std::function<void(const std::string&)> callback);
    void set_context_provider(std::function<std::string()> callback);
    void set_file_reloader(std::function<void(const std::string&)> callback);
    void set_active_filepath_provider(std::function<std::string()> callback);
    void set_voice_enabled(bool enabled, ai::voice::VoiceEngine* engine);
    void set_red_flag_resolver(std::function<void(int option, const std::string& hint)> callback);

    void append_message(const std::string& sender, const std::string& text, const std::string& raw_response = "");
    void show_red_flag_report(const RedFlagReport& report);
    void update_llama_settings();

private:
    static constexpr size_t MAX_HISTORY_MESSAGES = 20;

    void on_send_clicked();
    void on_clear_history_clicked();
    void on_rollback_clicked();

    void send_message_async(const std::string& user_text, const std::string& context_code);
    void apply_ai_files(const std::string& response);
    void setup_drag_and_drop();
    void setup_clipboard_paste();
    void setup_text_tags();
    void handle_dropped_file(const std::string& filepath);
    void handle_clipboard_image(const Glib::RefPtr<Gdk::Texture>& texture);

    void save_history();
    void load_history();
    std::filesystem::path get_session_file_path() const;
    bool is_allowed_source_file(const std::string& filepath) const;

    void update_speaker_button_ui();
    std::string strip_files_for_speech(const std::string& text);

    Gtk::Box m_TopBar{Gtk::Orientation::HORIZONTAL, 6};
    Gtk::Button m_BtnRollback;
    Gtk::Button m_BtnClearHistory;
    Gtk::CheckButton m_ChkIncludeContext;
    Gtk::CheckButton m_ChkUseLlama;
    Gtk::Button m_BtnMic{"🎤"};
    Gtk::Button m_BtnSpeaker;
    Gtk::Label m_LblSpeaker;

    Gtk::ScrolledWindow m_ScrolledWindow;
    Gtk::TextView m_ChatTextView;
    Glib::RefPtr<Gtk::TextBuffer> m_ChatBuffer;

    Gtk::Box m_ActionBox{Gtk::Orientation::VERTICAL, 4};
    Gtk::Button m_BtnApplyCode;
    Gtk::Box m_RedFlagBox{Gtk::Orientation::HORIZONTAL, 6};
    Gtk::Button m_BtnRedFlagOpt1;
    Gtk::Button m_BtnRedFlagOpt2;
    Gtk::Button m_BtnRedFlagOpt3;
    Gtk::Label m_StatusLabel;

    Gtk::Box m_InputBox{Gtk::Orientation::HORIZONTAL, 6};
    Gtk::TextView m_InputTextView;
    Gtk::Button m_BtnSend;

    std::string m_ProjectDir;
    std::string m_LastBackupTimestamp;
    std::string m_PendingCodeResponse;
    std::vector<ChatMessage> m_History;

    core::RoleManager m_RoleManager;

    std::function<void(const std::string&)> m_CodeInserter;
    std::function<std::string()> m_ContextProvider;
    std::function<void(const std::string&)> m_FileReloader;
    std::function<std::string()> m_ActiveFilepathProvider;
    std::function<void(int, const std::string&)> m_RedFlagResolver;

    bool m_VoiceEnabled{false};
    bool m_AutoSpeakEnabled{true};
    bool m_RedFlagActive{false};
    bool m_UpdatingLlamaCheck{false};
    ai::voice::VoiceEngine* m_VoiceEngine{nullptr};
};
