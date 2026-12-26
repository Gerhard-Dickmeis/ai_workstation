/**
 * @file ChatView.cpp
 * @brief Implementierung der Klasse ChatView für den interaktiven, stateful KI-Chat
 *        mit einem read-only Editor-Textbereich zum nahtlosen Selektieren und Kopieren.
 * @author Gerhard Dickmeis
 * @date 2026-11-12
 */

#include "gui/ChatView.hpp"
#include "ConfigManager.hpp"
#include "core/FileExtractor.hpp"
#include "core/I18n.h"
#include <giomm/file.h>
#include <glibmm/datetime.h>
#include <nlohmann/json.hpp>
#include <thread>
#include <regex>
#include <fstream>
#include <iostream>
#include <sstream>
#include <algorithm>
#include <array>

using json = nlohmann::json;

namespace {

struct LineExtractedFile {
    std::string path;
    std::string content;
};

std::string trim_horizontal(const std::string& s) {
    auto start = s.find_first_not_of(" \t");
    if (start == std::string::npos) return "";
    auto end = s.find_last_not_of(" \t");
    return s.substr(start, end - start + 1);
}

std::vector<std::string> split_csv(const std::string& csv) {
    std::vector<std::string> result;
    std::stringstream ss(csv);
    std::string item;
    while (std::getline(ss, item, ',')) {
        std::string trimmed = trim_horizontal(item);
        if (!trimmed.empty()) {
            result.push_back(trimmed);
        }
    }
    return result;
}

bool str_ends_with(const std::string& str, const std::string& suffix) {
    if (suffix.size() > str.size()) return false;
    return str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
}

void enable_vertical_cursor_selection(Gtk::TextView* tv) {
    if (!tv) return;
    tv->set_focusable(true);

    auto keyCtrl = Gtk::EventControllerKey::create();
    keyCtrl->signal_key_pressed().connect([tv](guint keyval, guint, Gdk::ModifierType state) -> bool {
        bool is_up = (keyval == GDK_KEY_Up || keyval == GDK_KEY_KP_Up);
        bool is_down = (keyval == GDK_KEY_Down || keyval == GDK_KEY_KP_Down);

        if (is_up || is_down) {
            bool shift = (static_cast<unsigned int>(state & Gdk::ModifierType::SHIFT_MASK) != 0);
            int count = is_up ? -1 : 1;
            g_signal_emit_by_name(tv->gobj(), "move-cursor", GTK_MOVEMENT_DISPLAY_LINES, count, shift ? TRUE : FALSE);
            return true;
        }
        return false;
    }, false);

    tv->add_controller(keyCtrl);
}

std::vector<LineExtractedFile> extract_files_line_by_line(const std::string& text) {
    std::vector<LineExtractedFile> files;
    std::vector<std::string> lines;

    {
        std::istringstream stream(text);
        std::string line;
        while (std::getline(stream, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            lines.push_back(std::move(line));
        }
    }

    bool in_file = false;
    std::string current_path;
    std::string current_content;

    std::regex file_start_regex(R"(^\s*<file\s+[^>]*path=["']([^"']+)["'][^>]*>(?:\s*<!\[CDATA\[)?\s*$)");
    std::regex file_start_simple(R"(^\s*<file\s+path=["']([^"']+)["'])");

    for (size_t i = 0; i < lines.size(); ++i) {
        const auto& line = lines[i];
        std::string trimmed = trim_horizontal(line);

        if (!in_file) {
            std::smatch match;
            if (std::regex_match(line, match, file_start_regex) || std::regex_search(line, match, file_start_simple)) {
                current_path = match[1].str();
                current_content.clear();
                in_file = true;

                auto close_tag = line.find('>');
                if (close_tag != std::string::npos) {
                    std::string remainder = line.substr(close_tag + 1);
                    auto cdata_pos = remainder.find("<![CDATA[");
                    if (cdata_pos != std::string::npos) {
                        remainder = remainder.substr(cdata_pos + 9);
                    }
                    std::string remainder_trimmed = trim_horizontal(remainder);
                    if (!remainder_trimmed.empty()) {
                        if (remainder_trimmed.find("]]></file>") != std::string::npos || remainder_trimmed.find("</file>") != std::string::npos) {
                            auto end_pos = remainder.find("]]></file>");
                            if (end_pos == std::string::npos) end_pos = remainder.find("</file>");
                            current_content = remainder.substr(0, end_pos);
                            files.push_back({current_path, current_content});
                            in_file = false;
                            current_path.clear();
                            current_content.clear();
                        } else {
                            current_content += remainder;
                            current_content += "\n";
                        }
                    }
                }
            }
        } else {
            if (trimmed == "]]></file>" || trimmed == "</file>" || trimmed == "]]>") {
                if (trimmed == "]]>" && (i + 1 < lines.size()) && trim_horizontal(lines[i + 1]) == "</file>") {
                    i++;
                }
                files.push_back({current_path, current_content});
                in_file = false;
                current_path.clear();
                current_content.clear();
            } else if (str_ends_with(trimmed, "]]></file>") || str_ends_with(trimmed, "</file>")) {
                size_t end_pos = line.rfind("]]></file>");
                if (end_pos == std::string::npos) {
                    end_pos = line.rfind("</file>");
                }
                current_content += line.substr(0, end_pos);
                files.push_back({current_path, current_content});
                in_file = false;
                current_path.clear();
                current_content.clear();
            } else {
                if (current_content.empty() && trimmed == "<![CDATA[") {
                    continue;
                }
                current_content += line;
                current_content += "\n";
            }
        }
    }

    return files;
}

void schedule_scroll_to_bottom(Gtk::ScrolledWindow& scrolledWindow) {
    auto do_scroll = [&scrolledWindow]() {
        auto vadj = scrolledWindow.get_vadjustment();
        if (vadj) {
            double target = std::max(0.0, vadj->get_upper() - vadj->get_page_size());
            vadj->set_value(target);
        }
    };

    Glib::signal_idle().connect([do_scroll]() {
        do_scroll();
        return false;
    });

    Glib::signal_timeout().connect_once([do_scroll]() {
        do_scroll();
    }, 40);

    Glib::signal_timeout().connect_once([do_scroll]() {
        do_scroll();
    }, 120);
}

} // namespace

ChatView::ChatView() : Gtk::Box(Gtk::Orientation::VERTICAL, 6) {
    set_margin(6);

    auto cssProvider = Gtk::CssProvider::create();
    cssProvider->load_from_string(
        "textview.chat-editor-view, textview.chat-editor-view text {"
        "  font-family: Monospace, monospace;"
        "  font-size: 13px;"
        "  line-height: 1.45;"
        "}"
    );
    Gtk::StyleContext::add_provider_for_display(
        Gdk::Display::get_default(),
        cssProvider,
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );

    // Rollback-Button
    m_BtnRollback.set_label(_("↩ Rollback"));
    m_BtnRollback.set_tooltip_text(_("Stellt den Quellcode-Stand vor der letzten KI-Änderung wieder her (keine Sicherung vorhanden)"));
    m_TopBar.append(m_BtnRollback);
    m_BtnRollback.set_sensitive(false);
    m_BtnRollback.signal_clicked().connect(sigc::mem_fun(*this, &ChatView::on_rollback_clicked));

    // Verlauf leeren
    m_BtnClearHistory.set_label(_("🗑 Verlauf leeren"));
    m_BtnClearHistory.set_tooltip_text(_("Löscht den Chatverlauf und verschiebt die Sitzung in den Papierkorb"));
    m_TopBar.append(m_BtnClearHistory);
    m_BtnClearHistory.signal_clicked().connect(sigc::mem_fun(*this, &ChatView::on_clear_history_clicked));

    // Kontext-Checkbox
    m_ChkIncludeContext.set_label(_("Kontext anhängen"));
    m_ChkIncludeContext.set_tooltip_text(_("Hängt den Quellcode der aktuell im Editor aktiven Datei an jede Anfrage an"));
    m_TopBar.append(m_ChkIncludeContext);
    m_ChkIncludeContext.set_active(true);

    // Lokales Llama-Checkbox
    m_ChkUseLlama.set_label(_("Lokales Llama"));
    m_ChkUseLlama.set_tooltip_text(_("Lokales LLaMA-Modell (Ollama) anstelle von Google Gemini verwenden"));
    m_TopBar.append(m_ChkUseLlama);

    m_ChkUseLlama.signal_toggled().connect([this]() {
        if (m_UpdatingLlamaCheck) return;
        auto iniPath = ConfigManager::getConfigFile();
        IniConfig cfg;
        if (cfg.load(iniPath.string())) {
            cfg.set("General", "UseLlama", m_ChkUseLlama.get_active() ? "true" : "false");
            cfg.save(iniPath.string());
        }
    });

    // Mikrofon-Button
    m_BtnMic.set_label("🎤");
    m_BtnMic.set_visible(false);
    m_BtnMic.set_has_frame(false);
    m_BtnMic.set_tooltip_text(_("Spracheingabe per Mikrofon in das Chat-Eingabefeld starten"));
    m_BtnMic.signal_clicked().connect([this]() {
        if (!m_VoiceEngine) return;
        if (m_VoiceEngine->is_listening()) {
            m_VoiceEngine->stop_listening();
            m_BtnMic.remove_css_class("workflow-running");
            m_BtnMic.set_label("🎤");
            m_BtnMic.set_tooltip_text(_("Spracheingabe per Mikrofon in das Chat-Eingabefeld starten"));
        } else {
            m_VoiceEngine->set_transcription_callback([this](const std::string& text) {
                Glib::signal_idle().connect([this, text]() {
                    auto buffer = m_InputTextView.get_buffer();
                    if (buffer) {
                        buffer->insert_at_cursor(text + " ");
                    }
                    return false;
                });
            });
            m_VoiceEngine->start_listening();
            m_BtnMic.add_css_class("workflow-running");
            m_BtnMic.set_label("🔴");
            m_BtnMic.set_tooltip_text(_("Spracheingabe stoppen (Aufnahme aktiv...)"));
        }
    });
    m_TopBar.append(m_BtnMic);

    // Lautsprecher-Button
    m_BtnSpeaker.set_visible(false);
    m_BtnSpeaker.set_has_frame(false);
    m_LblSpeaker.set_use_markup(true);
    m_BtnSpeaker.set_child(m_LblSpeaker);
    m_AutoSpeakEnabled = true;
    update_speaker_button_ui();

    m_BtnSpeaker.signal_clicked().connect([this]() {
        m_AutoSpeakEnabled = !m_AutoSpeakEnabled;
        update_speaker_button_ui();
    });
    m_TopBar.append(m_BtnSpeaker);

    append(m_TopBar);

    // Read-Only Editor-Verlauf (Gtk::TextView) einrichten
    m_ChatBuffer = Gtk::TextBuffer::create();
    setup_text_tags();
    m_ChatTextView.set_buffer(m_ChatBuffer);
    m_ChatTextView.set_editable(false);
    m_ChatTextView.set_cursor_visible(true);
    m_ChatTextView.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
    m_ChatTextView.set_left_margin(10);
    m_ChatTextView.set_right_margin(10);
    m_ChatTextView.set_top_margin(10);
    m_ChatTextView.set_bottom_margin(10);
    m_ChatTextView.set_monospace(true);
    m_ChatTextView.add_css_class("chat-editor-view");
    m_ChatTextView.set_tooltip_text(_("Chat-Verlauf (Read-Only Editor: Text frei selektier- und mit Strg+C kopierbar)"));
    enable_vertical_cursor_selection(&m_ChatTextView);

    m_ScrolledWindow.set_child(m_ChatTextView);
    m_ScrolledWindow.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    m_ScrolledWindow.set_vexpand(true);
    m_ScrolledWindow.set_hexpand(true);
    append(m_ScrolledWindow);

    // Aktions- und Statusbereich unter dem Editor-Chatverlauf
    m_BtnApplyCode.set_label(_("✓ Änderungen in Quellcode übernehmen"));
    m_BtnApplyCode.add_css_class("suggested-action");
    m_BtnApplyCode.set_tooltip_text(_("Schreibt die von der KI generierten Dateiblöcke direkt in das Projekt und aktualisiert den Editor"));
    m_BtnApplyCode.set_halign(Gtk::Align::START);
    m_BtnApplyCode.set_visible(false);
    m_BtnApplyCode.signal_clicked().connect([this]() {
        if (!m_PendingCodeResponse.empty()) {
            apply_ai_files(m_PendingCodeResponse);
            m_PendingCodeResponse.clear();
            m_BtnApplyCode.set_visible(false);
        }
    });
    m_ActionBox.append(m_BtnApplyCode);

    m_BtnRedFlagOpt1.set_label(_("[1] Mit Hinweis wiederholen"));
    m_BtnRedFlagOpt1.set_tooltip_text(_("Setzt den Prompt auf 'Hinweis: ' – gib im Eingabefeld eine Instruktion zur Lösung ein"));
    m_BtnRedFlagOpt1.signal_clicked().connect([this]() {
        auto buffer = m_InputTextView.get_buffer();
        buffer->set_text("Hinweis: ");
        m_InputTextView.grab_focus();
    });

    m_BtnRedFlagOpt2.set_label(_("[2] Schritt überspringen"));
    m_BtnRedFlagOpt2.set_tooltip_text(_("Überspringt die aktuelle Etappe und setzt die Arbeit mit dem nächsten Teilschritt fort"));
    m_BtnRedFlagOpt2.signal_clicked().connect([this]() {
        m_RedFlagActive = false;
        m_RedFlagBox.set_visible(false);
        append_message(_("Du"), _("[2] Diesen Teilschritt überspringen"));
        if (m_RedFlagResolver) {
            m_RedFlagResolver(2, "");
        }
    });

    m_BtnRedFlagOpt3.set_label(_("[3] Rollback"));
    m_BtnRedFlagOpt3.set_tooltip_text(_("Verwirft alle Änderungen dieses Teilschritts und stellt den vorherigen Sicherungspunkt wieder her"));
    m_BtnRedFlagOpt3.signal_clicked().connect([this]() {
        m_RedFlagActive = false;
        m_RedFlagBox.set_visible(false);
        append_message(_("Du"), _("[3] Rollback zum vorherigen Checkpoint"));
        if (m_RedFlagResolver) {
            m_RedFlagResolver(3, "");
        }
    });

    m_RedFlagBox.append(m_BtnRedFlagOpt1);
    m_RedFlagBox.append(m_BtnRedFlagOpt2);
    m_RedFlagBox.append(m_BtnRedFlagOpt3);
    m_RedFlagBox.set_visible(false);
    m_ActionBox.append(m_RedFlagBox);

    m_StatusLabel.set_halign(Gtk::Align::START);
    m_StatusLabel.set_visible(false);
    m_ActionBox.append(m_StatusLabel);

    append(m_ActionBox);

    // Eingabebereich
    m_InputTextView.set_vexpand(false);
    m_InputTextView.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
    m_InputTextView.set_tooltip_text(_("Prompt-Eingabe (Strg+V für Zwischenablage-Bilder, Drag-and-Drop für Dateien unterstützt)"));
    auto inputScroll = Gtk::manage(new Gtk::ScrolledWindow());
    inputScroll->set_child(m_InputTextView);
    inputScroll->set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    inputScroll->set_hexpand(true);
    inputScroll->set_size_request(-1, 60);

    m_BtnSend.set_label(_("Senden ➤"));
    m_BtnSend.set_tooltip_text(_("Prompt an das KI-Modell absenden"));
    m_BtnSend.signal_clicked().connect(sigc::mem_fun(*this, &ChatView::on_send_clicked));
    m_InputBox.append(*inputScroll);
    m_InputBox.append(m_BtnSend);
    append(m_InputBox);

    m_ProjectDir = std::filesystem::current_path().string();
    setup_drag_and_drop();
    setup_clipboard_paste();
    update_llama_settings();
    load_history();
}

void ChatView::setup_text_tags() {
    if (!m_ChatBuffer) return;

    auto tag_user = m_ChatBuffer->create_tag("sender_user");
    tag_user->property_weight() = PANGO_WEIGHT_BOLD;
    tag_user->property_foreground() = "#2980b9";

    auto tag_gemini = m_ChatBuffer->create_tag("sender_gemini");
    tag_gemini->property_weight() = PANGO_WEIGHT_BOLD;
    tag_gemini->property_foreground() = "#8e44ad";

    auto tag_llama = m_ChatBuffer->create_tag("sender_llama");
    tag_llama->property_weight() = PANGO_WEIGHT_BOLD;
    tag_llama->property_foreground() = "#d35400";

    auto tag_data = m_ChatBuffer->create_tag("sender_data");
    tag_data->property_weight() = PANGO_WEIGHT_BOLD;
    tag_data->property_foreground() = "#16a085";

    auto tag_system = m_ChatBuffer->create_tag("sender_system");
    tag_system->property_weight() = PANGO_WEIGHT_BOLD;
    tag_system->property_foreground() = "#e67e22";

    auto tag_other = m_ChatBuffer->create_tag("sender_other");
    tag_other->property_weight() = PANGO_WEIGHT_BOLD;
    tag_other->property_foreground() = "#7f8c8d";

    auto tag_timestamp = m_ChatBuffer->create_tag("timestamp");
    tag_timestamp->property_foreground() = "#888888";
    tag_timestamp->property_scale() = 0.88;

    auto tag_divider = m_ChatBuffer->create_tag("divider");
    tag_divider->property_foreground() = "#555555";

    auto tag_thought = m_ChatBuffer->create_tag("thought");
    tag_thought->property_style() = Pango::Style::ITALIC;
    tag_thought->property_foreground() = "#95a5a6";

    auto tag_code = m_ChatBuffer->create_tag("code_block");
    tag_code->property_family() = "Monospace";
    tag_code->property_background() = "rgba(0, 0, 0, 0.12)";

    auto tag_rf_hdr = m_ChatBuffer->create_tag("red_flag_header");
    tag_rf_hdr->property_foreground() = "#e74c3c";
    tag_rf_hdr->property_weight() = PANGO_WEIGHT_BOLD;
    tag_rf_hdr->property_scale() = 1.15;

    auto tag_rf_bold = m_ChatBuffer->create_tag("red_flag_bold");
    tag_rf_bold->property_weight() = PANGO_WEIGHT_BOLD;
}

void ChatView::update_llama_settings() {
    auto iniPath = ConfigManager::getConfigFile();
    IniConfig cfg;
    bool loaded = cfg.load(iniPath.string());
    bool hasLlamaSection = loaded && cfg.hasSection("Llama");

    m_UpdatingLlamaCheck = true;
    if (!hasLlamaSection) {
        m_ChkUseLlama.set_sensitive(false);
        m_ChkUseLlama.set_active(false);
        m_ChkUseLlama.set_tooltip_text(_("Keine [Llama]-Einstellung in der projekt.ini vorhanden"));
    } else {
        m_ChkUseLlama.set_sensitive(true);
        bool useLlama = cfg.get("General", "UseLlama", "false") == "true";
        m_ChkUseLlama.set_active(useLlama);
        m_ChkUseLlama.set_tooltip_text(_("Lokales LLaMA-Modell (Ollama) anstelle von Google Gemini verwenden"));
    }
    m_UpdatingLlamaCheck = false;
}

void ChatView::update_speaker_button_ui() {
    m_LblSpeaker.set_use_markup(true);
    if (m_AutoSpeakEnabled) {
        m_LblSpeaker.set_markup("<span foreground='#2ecc71' font='14'>🔊</span>");
        m_BtnSpeaker.set_tooltip_text(_("Automatische Sprachausgabe: Aktiviert (Klicken zum Stummschalten)"));
    } else {
        m_LblSpeaker.set_markup("<span foreground='#e74c3c' font='14'>🔇</span>");
        m_BtnSpeaker.set_tooltip_text(_("Automatische Sprachausgabe: Stummgeschaltet (Klicken zum Aktivieren)"));
    }
}

std::string ChatView::strip_files_for_speech(const std::string& text) {
    std::regex thoughtRegex(R"(<thought>[\s\S]*?</thought>)");
    std::string textWithoutThoughts = std::regex_replace(text, thoughtRegex, "");

    std::vector<std::string> lines;
    std::istringstream stream(textWithoutThoughts);
    std::string rawLine;
    while (std::getline(stream, rawLine)) {
        if (!rawLine.empty() && rawLine.back() == '\r') {
            rawLine.pop_back();
        }
        lines.push_back(std::move(rawLine));
    }

    bool inFileBlock = false;
    std::regex startLineRegex(R"(^\s*<file\s+[^>]*path=["']([^"']+)["'][^>]*>(?:\s*<!\[CDATA\[)?\s*$)");
    std::regex startLineSimple(R"(^\s*<file\s+path=["']([^"']+)["'])");

    std::string spokenText;

    for (const auto& line : lines) {
        std::string trimmed = trim_horizontal(line);

        if (!inFileBlock) {
            std::smatch match;
            if (std::regex_match(line, match, startLineRegex) || std::regex_search(line, match, startLineSimple)) {
                inFileBlock = true;
            } else {
                spokenText += line;
                spokenText += "\n";
            }
        } else {
            if (trimmed == "]]></file>" || trimmed == "</file>" || trimmed == "]]>" || str_ends_with(trimmed, "</file>")) {
                inFileBlock = false;
            }
        }
    }

    std::regex multiNewline(R"(\n{3,})");
    spokenText = std::regex_replace(spokenText, multiNewline, "\n\n");

    auto first = spokenText.find_first_not_of(" \t\n\r");
    if (first == std::string::npos) {
        return "";
    }
    auto last = spokenText.find_last_not_of(" \t\n\r");
    return spokenText.substr(first, (last - first + 1));
}

std::filesystem::path ChatView::get_session_file_path() const {
    std::filesystem::path dir = std::filesystem::path(m_ProjectDir) / ".orchestrator";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir / "ai_chat_session.json";
}

void ChatView::save_history() {
    if (m_ProjectDir.empty()) return;

    json j = json::array();
    size_t startIndex = (m_History.size() > MAX_HISTORY_MESSAGES)
                        ? (m_History.size() - MAX_HISTORY_MESSAGES)
                        : 0;

    for (size_t i = startIndex; i < m_History.size(); ++i) {
        j.push_back({
            {"role", m_History[i].role},
            {"content", m_History[i].content}
        });
    }

    std::ofstream ofs(get_session_file_path());
    if (ofs.is_open()) {
        ofs << j.dump(4);
    }
}

void ChatView::load_history() {
    if (m_ChatBuffer) {
        m_ChatBuffer->set_text("");
    }
    m_PendingCodeResponse.clear();
    m_BtnApplyCode.set_visible(false);
    m_RedFlagBox.set_visible(false);
    m_StatusLabel.set_visible(false);
    m_History.clear();

    if (m_ProjectDir.empty()) return;

    std::filesystem::path sessionFile = get_session_file_path();
    if (!std::filesystem::exists(sessionFile)) return;

    try {
        std::ifstream ifs(sessionFile);
        if (ifs.is_open()) {
            json j;
            ifs >> j;
            if (j.is_array()) {
                bool useLlama = m_ChkUseLlama.get_sensitive() && m_ChkUseLlama.get_active();
                for (const auto& item : j) {
                    if (item.contains("role") && item.contains("content")) {
                        std::string role = item["role"].get<std::string>();
                        std::string content = item["content"].get<std::string>();
                        m_History.push_back({role, content});

                        std::string displaySender = (role == "assistant") ? (useLlama ? "Llama" : "Gemini") : _("Du");
                        append_message(displaySender, content, (role == "assistant") ? content : "");
                    }
                }
            }
        }
    } catch (const std::exception& e) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << _("[!] Fehler beim Laden der Chat-Historie: ") << e.what() << std::endl;
    }

    schedule_scroll_to_bottom(m_ScrolledWindow);
}

void ChatView::on_clear_history_clicked() {
    m_History.clear();
    if (m_ChatBuffer) {
        m_ChatBuffer->set_text("");
    }
    m_PendingCodeResponse.clear();
    m_BtnApplyCode.set_visible(false);
    m_RedFlagBox.set_visible(false);
    m_StatusLabel.set_visible(false);

    auto sessionPath = get_session_file_path();
    if (std::filesystem::exists(sessionPath)) {
        try {
            auto gfile = Gio::File::create_for_path(sessionPath.string());
            if (gfile && gfile->query_exists()) {
                gfile->trash();
            }
        } catch (...) {
            std::error_code ec;
            std::filesystem::remove(sessionPath, ec);
        }
    }
    append_message("System", _("[*] Projektbezogener Chat-Verlauf wurde in den Papierkorb verschoben."));
}

void ChatView::set_project_dir(const std::string& dir) {
    m_ProjectDir = dir;
    update_llama_settings();
    load_history();
}

void ChatView::set_code_inserter(std::function<void(const std::string&)> callback) {
    m_CodeInserter = callback;
}

void ChatView::set_context_provider(std::function<std::string()> callback) {
    m_ContextProvider = callback;
}

bool ChatView::is_allowed_source_file(const std::string& filepath) const {
    const std::string defaultExts = ".cpp,.cc,.cxx,.h,.hpp,.hxx,.hh,.sh,.md,.po,.pot,.txt";
    const std::string defaultFiles = "Makefile,makefile,Doxyfile,doxyfile";

    std::string allowedExtsStr = defaultExts;
    std::string allowedFilesStr = defaultFiles;


    auto iniPath = ConfigManager::getConfigFile();
    IniConfig cfg;
    if (cfg.load(iniPath.string())) {
        if (cfg.get("ChatView", "AllowedExt", "").empty())
        {
            cfg.set("ChatView", "AllowedExt", defaultExts);
            cfg.save(iniPath.string());
        }
        allowedExtsStr = cfg.get("ChatView", "AllowedExt", defaultExts);

        if (cfg.get("ChatView", "AllowedFiles", "").empty())
        {
            cfg.set("ChatView", "AllowedFiles", defaultFiles);
            cfg.save(iniPath.string());
        }
        allowedFilesStr = cfg.get("ChatView", "AllowedFiles", defaultFiles);
    }



    std::filesystem::path p(filepath);
    std::string filename = p.filename().string();
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    auto allowedFiles = split_csv(allowedFilesStr);
    for (const auto& allowedFile : allowedFiles) {
        if (filename == allowedFile) {
            return true;
        }
    }

    auto allowedExts = split_csv(allowedExtsStr);
    for (auto allowedExt : allowedExts) {
        std::transform(allowedExt.begin(), allowedExt.end(), allowedExt.begin(), ::tolower);
        if (!allowedExt.empty() && allowedExt.front() != '.') {
            allowedExt = "." + allowedExt;
        }
        if (ext == allowedExt) {
            return true;
        }
    }

    return false;
}

void ChatView::on_rollback_clicked() {
    if (m_LastBackupTimestamp.empty()) return;
    IniConfig config;
    AgentExecutor executor(m_ProjectDir, config);
    executor.rollback(m_LastBackupTimestamp);
    append_message("System", _("↩ Erfolgreich zum letzten Stand zurückgekehrt (Checkpoint: ") + m_LastBackupTimestamp + ")");
    m_BtnRollback.set_sensitive(false);
    m_BtnRollback.set_tooltip_text(_("Stellt den Quellcode-Stand vor der letzten KI-Änderung wieder her (keine Sicherung vorhanden)"));
    m_LastBackupTimestamp.clear();

    if (m_ActiveFilepathProvider && m_FileReloader) {
        std::string curFile = m_ActiveFilepathProvider();
        if (!curFile.empty() && std::filesystem::exists(curFile)) {
            m_FileReloader(curFile);
        }
    }
}

void ChatView::set_red_flag_resolver(std::function<void(int option, const std::string& hint)> callback) {
    m_RedFlagResolver = std::move(callback);
}

void ChatView::show_red_flag_report(const RedFlagReport& report) {
    m_RedFlagActive = true;
    if (!m_ChatBuffer) return;

    auto end_iter = m_ChatBuffer->end();

    if (m_ChatBuffer->size() > 0) {
        m_ChatBuffer->insert_with_tag(end_iter, "\n\n─────────────────────────────────────────────────────────────────\n", "divider");
        end_iter = m_ChatBuffer->end();
    }

    m_ChatBuffer->insert_with_tag(end_iter, std::string("🚩 ") + _("4-PUNKTE-LAGEBERICHT: ROTE FAHNE") + "\n\n", "red_flag_header");
    end_iter = m_ChatBuffer->end();

    m_ChatBuffer->insert_with_tag(end_iter, std::string(_("1. Wo stehen wir?")) + "\n", "red_flag_bold");
    end_iter = m_ChatBuffer->end();
    m_ChatBuffer->insert(end_iter, report.currentPosition + "\n\n");
    end_iter = m_ChatBuffer->end();

    m_ChatBuffer->insert_with_tag(end_iter, std::string(_("2. Was ist das Problem?")) + "\n", "red_flag_bold");
    end_iter = m_ChatBuffer->end();
    m_ChatBuffer->insert(end_iter, report.problemDescription + "\n\n");
    end_iter = m_ChatBuffer->end();

    m_ChatBuffer->insert_with_tag(end_iter, std::string(_("3. Warum stoppe ich?")) + "\n", "red_flag_bold");
    end_iter = m_ChatBuffer->end();
    m_ChatBuffer->insert(end_iter, report.stopReason + "\n\n");
    end_iter = m_ChatBuffer->end();

    m_ChatBuffer->insert_with_tag(end_iter, std::string(_("4. Optionen zur Auswahl:")) + "\n", "red_flag_bold");
    end_iter = m_ChatBuffer->end();
    m_ChatBuffer->insert(end_iter,
        std::string(_("  [1] Weiterer Versuch mit individuellem Hinweis")) + "\n" +
        std::string(_("  [2] Diesen Teilschritt überspringen und fortfahren")) + "\n" +
        std::string(_("  [3] Rollback zum vorherigen Checkpoint")) + "\n"
    );

    m_RedFlagBox.set_visible(true);

    m_ChatTextView.scroll_to(m_ChatBuffer->get_insert(), 0.0);
    schedule_scroll_to_bottom(m_ScrolledWindow);
}

void ChatView::on_send_clicked() {
    auto buffer = m_InputTextView.get_buffer();
    std::string text = buffer->get_text();
    if (text.empty()) return;
    buffer->set_text("");

    if (m_RedFlagActive) {
        m_RedFlagActive = false;
        m_RedFlagBox.set_visible(false);
        append_message(_("Du"), text);

        std::string trimmed = text;
        trimmed.erase(0, trimmed.find_first_not_of(" \t\r\n"));
        trimmed.erase(trimmed.find_last_not_of(" \t\r\n") + 1);

        if (trimmed == "2" || trimmed == "[2]") {
            if (m_RedFlagResolver) m_RedFlagResolver(2, "");
            return;
        } else if (trimmed == "3" || trimmed == "[3]") {
            if (m_RedFlagResolver) m_RedFlagResolver(3, "");
            return;
        } else {
            std::string hint = trimmed;
            if (hint.rfind("Hinweis:", 0) == 0) {
                hint = hint.substr(8);
            } else if (hint.rfind("[1]", 0) == 0 || hint.rfind("1", 0) == 0) {
                hint = hint.substr(hint.find_first_of(" \t\n\r") != std::string::npos ? hint.find_first_of(" \t\n\r") + 1 : 1);
            }
            hint.erase(0, hint.find_first_not_of(" \t\r\n"));
            append_message("Data", _("Verstanden. Ich nehme die Arbeit an dieser Etappe mit deinem Hinweis wieder auf..."));
            if (m_RedFlagResolver) m_RedFlagResolver(1, hint);
            return;
        }
    }

    std::string context_code = "";
    if (m_ChkIncludeContext.get_active() && m_ContextProvider) {
        context_code = m_ContextProvider();
    }

    append_message(_("Du"), text);
    send_message_async(text, context_code);
}

void ChatView::send_message_async(const std::string& user_text, const std::string& context_code) {
    m_BtnSend.set_sensitive(false);
    m_BtnSend.set_tooltip_text(_("KI-Antwort wird generiert... bitte warten"));

    std::string activeFilepath = "";
    if (m_ActiveFilepathProvider) {
        activeFilepath = m_ActiveFilepathProvider();
        if (!activeFilepath.empty() && activeFilepath.find(m_ProjectDir) == 0) {
            activeFilepath = activeFilepath.substr(m_ProjectDir.length());
            if (!activeFilepath.empty() && (activeFilepath[0] == '/' || activeFilepath[0] == '\\')) {
                activeFilepath = activeFilepath.substr(1);
            }
        }
    }

    m_History.push_back({"user", user_text});
    if (m_History.size() > MAX_HISTORY_MESSAGES) {
        m_History.erase(m_History.begin(), m_History.begin() + (m_History.size() - MAX_HISTORY_MESSAGES));
    }
    save_history();

    bool useLlama = m_ChkUseLlama.get_sensitive() && m_ChkUseLlama.get_active();
    std::string providerName = useLlama ? "Llama" : "Gemini";

    m_StatusLabel.set_markup(std::string("⏳ <i>") + _("Generiert Antwort... bitte warten") + "</i>");
    m_StatusLabel.set_visible(true);

    schedule_scroll_to_bottom(m_ScrolledWindow);

    if (m_VoiceEnabled && m_VoiceEngine && m_AutoSpeakEnabled) {
        m_VoiceEngine->speak(_("Bitte warten..."));
    }

    std::vector<ChatMessage> requestPayload = m_History;
    if (!context_code.empty() && !requestPayload.empty()) {
        std::string enrichedLastPrompt = requestPayload.back().content + "\n\n=== AKTUELLER DATEI-KONTEXT ===\n";
        if (!activeFilepath.empty()) {
            enrichedLastPrompt += "Dateipfad: " + activeFilepath + "\n";
        }
        enrichedLastPrompt += context_code;
        requestPayload.back().content = enrichedLastPrompt;
    }

    std::thread([this, requestPayload, useLlama, providerName]() {
        try {
            IniConfig config;
            config.load(ConfigManager::getConfigFile().string());

            std::string modelId;
            std::string endpoint = "http://localhost:11434/v1";
            long timeout = 180L;

            if (useLlama) {
                modelId = config.get("Llama", "ModelId", "llama3");
                endpoint = config.get("Llama", "Endpoint", "http://localhost:11434/v1");
                timeout = config.get("Llama", "Timeout Seconds", 180L);
            } else {
                modelId = config.get("Gemini", "ModelId", "gemini-3.8-flash");
                timeout = config.get("Gemini", "Timeout Seconds", 180L);
            }

            GeminiClient client(modelId, useLlama, endpoint, timeout);
            std::string systemPrompt = m_RoleManager.getRoleContent(core::RoleType::Chat);
            std::string response = client.generateContent(requestPayload, systemPrompt);

            Glib::signal_idle().connect([this, response, providerName]() {
                m_StatusLabel.set_visible(false);

                m_History.push_back({"assistant", response});
                if (m_History.size() > MAX_HISTORY_MESSAGES) {
                    m_History.erase(m_History.begin(), m_History.begin() + (m_History.size() - MAX_HISTORY_MESSAGES));
                }
                save_history();

                append_message(providerName, response, response);
                m_BtnSend.set_sensitive(true);
                m_BtnSend.set_tooltip_text(_("Prompt an das KI-Modell absenden"));

                if (m_VoiceEnabled && m_VoiceEngine && m_AutoSpeakEnabled) {
                    std::string text_to_speak = strip_files_for_speech(response);
                    if (!text_to_speak.empty()) {
                        m_VoiceEngine->speak(text_to_speak);
                    }
                }

                return false;
            });
        } catch (const std::exception& e) {
            std::string err = e.what();
            Glib::signal_idle().connect([this, err]() {
                m_StatusLabel.set_visible(false);
                append_message("System", std::string(_("Fehler bei KI-Anfrage: ")) + err);
                m_BtnSend.set_sensitive(true);
                m_BtnSend.set_tooltip_text(_("Prompt an das KI-Modell absenden"));
                return false;
            });
        }
    }).detach();
}

void ChatView::apply_ai_files(const std::string& response) {
    IniConfig config;
    AgentExecutor executor(m_ProjectDir, config);
    m_LastBackupTimestamp = executor.createBackupBeforeChange();
    m_BtnRollback.set_sensitive(true);
    m_BtnRollback.set_tooltip_text(_("Stellt den Quellcode-Stand vor der letzten Änderung wieder her (Checkpoint: ") + m_LastBackupTimestamp + ")");
    int updatedCount = 0;
    int blockedCount = 0;

    auto extractedFiles = extract_files_line_by_line(response);

    if (extractedFiles.empty()) {
        FileExtractor extractor("<file", "</file>", "<![CDATA[", "]]>");
        auto fallbackFiles = extractor.extract(response);
        for (const auto& file : fallbackFiles) {
            extractedFiles.push_back({file.path, file.content});
        }
    }

    for (const auto& file : extractedFiles) {
        if (is_allowed_source_file(file.path) && !file.content.empty()) {
            std::filesystem::path fullPath = std::filesystem::path(m_ProjectDir) / file.path;
            std::error_code ec;
            std::filesystem::create_directories(fullPath.parent_path(), ec);
            
            std::ofstream ofs(fullPath);
            if (ofs.is_open()) {
                ofs << file.content;
                ofs.close();
                updatedCount++;
                
                if (m_FileReloader) {
                    m_FileReloader(fullPath.string());
                }
            } else {
                // ToDo: Noch auf neues Log System umstellen
                std::cerr << _("[!] [ChatView] Konnte Datei nicht öffnen: ") << fullPath.string() << std::endl;
            }
        } else {
            blockedCount++;
            // ToDo: Noch auf neues Log System umstellen
            std::cerr << _("[!] [ChatView] Datei abgelehnt: ") << file.path << std::endl;
        }
    }

    std::string summary = "[*] " + std::to_string(updatedCount) + " " + _("Quelldatei(en) übernommen und Editor aktualisiert.");
    if (blockedCount > 0) {
        summary += " (" + std::to_string(blockedCount) + " " + _("ungültige Einträge ignoriert") + ")";
    }
    append_message("System", summary);
}

void ChatView::set_file_reloader(std::function<void(const std::string&)> callback) {
    m_FileReloader = callback;
}

void ChatView::set_active_filepath_provider(std::function<std::string()> callback) {
    m_ActiveFilepathProvider = callback;
}

void ChatView::append_message(const std::string& sender, const std::string& text, const std::string& raw_response) {
    if (!m_ChatBuffer) return;

    auto end_iter = m_ChatBuffer->end();

    if (m_ChatBuffer->size() > 0) {
        m_ChatBuffer->insert_with_tag(end_iter, "\n\n─────────────────────────────────────────────────────────────────\n", "divider");
        end_iter = m_ChatBuffer->end();
    }

    auto now = Glib::DateTime::create_now_local();
    std::string timeStr = now.format("[%H:%M] ");
    m_ChatBuffer->insert_with_tag(end_iter, timeStr, "timestamp");
    end_iter = m_ChatBuffer->end();

    std::string senderTag = "sender_other";
    if (sender == "Du" || sender == _("Du")) senderTag = "sender_user";
    else if (sender == "Gemini") senderTag = "sender_gemini";
    else if (sender == "Llama") senderTag = "sender_llama";
    else if (sender == "Data" || sender == _("Data")) senderTag = "sender_data";
    else if (sender == "System" || sender == _("System")) senderTag = "sender_system";

    m_ChatBuffer->insert_with_tag(end_iter, sender + ":\n", senderTag);
    end_iter = m_ChatBuffer->end();

    std::string mainText = text;
    std::string rationaleText;
    std::regex thoughtRegex(R"(<thought>([\s\S]*?)</thought>)");
    std::smatch match;
    if (std::regex_search(mainText, match, thoughtRegex)) {
        rationaleText = match[1].str();
        mainText = std::regex_replace(mainText, thoughtRegex, "");
        auto first = mainText.find_first_not_of(" \t\n\r");
        if (first != std::string::npos) {
            mainText = mainText.substr(first);
        } else {
            mainText.clear();
        }
    }

    if (!rationaleText.empty()) {
        auto first = rationaleText.find_first_not_of(" \t\n\r");
        if (first != std::string::npos) {
            auto last = rationaleText.find_last_not_of(" \t\n\r");
            rationaleText = rationaleText.substr(first, last - first + 1);
        }
        m_ChatBuffer->insert_with_tag(end_iter, "💭 " + std::string(_("Gedankengang:")) + "\n", "thought");
        end_iter = m_ChatBuffer->end();
        m_ChatBuffer->insert_with_tag(end_iter, rationaleText + "\n\n", "thought");
        end_iter = m_ChatBuffer->end();
    }

    std::istringstream stream(mainText);
    std::string line;
    bool inCode = false;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("```", 0) == 0) {
            inCode = !inCode;
            m_ChatBuffer->insert_with_tag(end_iter, line + "\n", "code_block");
            end_iter = m_ChatBuffer->end();
            continue;
        }
        if (inCode) {
            m_ChatBuffer->insert_with_tag(end_iter, line + "\n", "code_block");
        } else {
            m_ChatBuffer->insert(end_iter, line + "\n");
        }
        end_iter = m_ChatBuffer->end();
    }

    if ((sender == "Gemini" || sender == "Llama") && !raw_response.empty()) {
        auto detectedFiles = extract_files_line_by_line(raw_response);
        if (!detectedFiles.empty() || raw_response.find("```") != std::string::npos) {
            m_PendingCodeResponse = raw_response;
            m_BtnApplyCode.set_visible(true);
        }
    }

    m_ChatTextView.scroll_to(m_ChatBuffer->get_insert(), 0.0);
    schedule_scroll_to_bottom(m_ScrolledWindow);
}

void ChatView::setup_drag_and_drop() {
    auto create_target = [this]() {
        auto drop_target = Gtk::DropTarget::create(GDK_TYPE_FILE_LIST, Gdk::DragAction::COPY | Gdk::DragAction::MOVE);
        drop_target->signal_drop().connect([this](const Glib::ValueBase& value, double, double) -> bool {
            try {
                if (!value.gobj()) return false;
                if (G_VALUE_HOLDS(value.gobj(), GDK_TYPE_FILE_LIST)) {
                    auto file_list = static_cast<GdkFileList*>(g_value_get_boxed(value.gobj()));
                    if (file_list) {
                        GSList* files = gdk_file_list_get_files(file_list);
                        for (GSList* l = files; l != nullptr; l = l->next) {
                            GFile* gfile = G_FILE(l->data);
                            if (gfile) {
                                char* path_str = g_file_get_path(gfile);
                                if (path_str) {
                                    std::string filepath(path_str);
                                    g_free(path_str);
                                    handle_dropped_file(filepath);
                                }
                            }
                        }
                        return true;
                    }
                }
            } catch (...) {}
            return false;
        }, false);
        return drop_target;
    };

    add_controller(create_target());
    m_InputTextView.add_controller(create_target());
}

void ChatView::handle_dropped_file(const std::string& filepath) {
    std::filesystem::path p(filepath);
    std::string filename = p.filename().string();
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    auto buffer = m_InputTextView.get_buffer();
    if (!buffer) return;
    std::string current_input = buffer->get_text();

    if (is_allowed_source_file(filepath)) {
        try {
            std::string content = Glib::file_get_contents(filepath);
            std::string new_input = current_input + (current_input.empty() ? "" : "\n") +
                                    "--- Datei: " + filename + " ---\n```\n" + content + "\n```\n";
            buffer->set_text(new_input);
            append_message("System", std::string(_("[*] Quell-/Textdatei erfolgreich geladen: ")) + filename);
        } catch (...) {
            append_message("System", std::string(_("[!] Konnte Datei nicht lesen: ")) + filename);
        }
    } else if (ext == ".pdf") {
        std::string cmd = "pdftotext -layout \"" + filepath + "\" - 2>/dev/null";
        std::array<char, 128> pipe_buffer;
        std::string pdf_text;
        FILE* pipe = popen(cmd.c_str(), "r");
        if (pipe) {
            while (fgets(pipe_buffer.data(), pipe_buffer.size(), pipe) != nullptr) {
                pdf_text += pipe_buffer.data();
            }
            pclose(pipe);
        }
        if (!pdf_text.empty()) {
            std::string new_input = current_input + (current_input.empty() ? "" : "\n") +
                                    "--- PDF-Inhalt (" + filename + ") ---\n" + pdf_text + "\n";
            buffer->set_text(new_input);
            append_message("System", std::string(_("[*] PDF-Inhalt erfolgreich extrahiert und bereitgestellt: ")) + filename);
        } else {
            append_message("System", std::string(_("[!] Konnte keinen Text aus PDF extrahieren: ")) + filename);
        }
    } else {
        append_message("System", std::string(_("[!] Dateityp nicht unterstützt oder abgelehnt: ")) + filename);
    }
}

void ChatView::setup_clipboard_paste() {
    auto key_controller = Gtk::EventControllerKey::create();
    key_controller->signal_key_pressed().connect([this](guint keyval, guint, Gdk::ModifierType state) {
        bool ctrl = (static_cast<unsigned int>(state & Gdk::ModifierType::CONTROL_MASK) != 0);
        if (ctrl && (keyval == GDK_KEY_v || keyval == GDK_KEY_V)) {
            auto clipboard = m_InputTextView.get_clipboard();
            if (clipboard) {
                clipboard->read_texture_async([this](const Glib::RefPtr<Gio::AsyncResult>& result) {
                    try {
                        auto clipboard_local = m_InputTextView.get_clipboard();
                        auto texture = clipboard_local->read_texture_finish(result);
                        if (texture) {
                            Glib::signal_idle().connect([this, texture]() {
                                handle_clipboard_image(texture);
                                return false;
                            });
                        }
                    } catch (...) {}
                });
            }
        }
        return false;
    }, false);
    add_controller(key_controller);
}

void ChatView::handle_clipboard_image(const Glib::RefPtr<Gdk::Texture>& /*texture*/) {
    try {
        append_message("System", _("[*] Screenshot aus der Zwischenablage empfangen und bereitgestellt."));
        auto buffer = m_InputTextView.get_buffer();
        buffer->set_text(buffer->get_text() + " [Screenshot eingefügt aus Zwischenablage]");
    } catch (const std::exception& e) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << _("[!] Fehler beim Verarbeiten des Clipboard-Bildes: ") << e.what() << std::endl;
    }
}

void ChatView::set_voice_enabled(bool enabled, ai::voice::VoiceEngine* engine) {
    m_VoiceEnabled = enabled;
    m_VoiceEngine = engine;

    m_BtnMic.set_visible(enabled);
    m_BtnSpeaker.set_visible(enabled);
    update_speaker_button_ui();
    
    m_TopBar.queue_resize();
}
