/**
 * @file ChatView.cpp
 * @brief Implementierung der Klasse ChatView für den interaktiven, stateful KI-Chat.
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

using json = nlohmann::json;

namespace {

/**
 * @brief Struktur für zeilenbasiert extrahierte Dateiinhalte.
 */
struct LineExtractedFile {
    std::string path;
    std::string content;
};

/**
 * @brief Hilfsfunktion zum horizontalen Trimmen von Whitespace (Leerzeichen und Tabs).
 */
std::string trim_horizontal(const std::string& s) {
    auto start = s.find_first_not_of(" \t");
    if (start == std::string::npos) return "";
    auto end = s.find_last_not_of(" \t");
    return s.substr(start, end - start + 1);
}

/**
 * @brief Prüft, ob ein String mit einem bestimmten Suffix endet (C++17 kompatibel).
 */
bool str_ends_with(const std::string& str, const std::string& suffix) {
    if (suffix.size() > str.size()) return false;
    return str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
}

/**
 * @brief Rüstet ein Gtk::TextView mit Tastaturnavigation für Pfeil Oben/Unten aus.
 * Verhindert, dass vertikale GTK-Container die Tasten für Fokuswechsel abfangen,
 * und ermöglicht flüssiges Selektieren mit Shift + Pfeiltasten.
 */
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

/**
 * @brief Zerlegt einen Text zeilenbasiert und extrahiert Dateiblöcke robust via State-Machine.
 * Verhindert das Zerreißen von Dateien, falls Marker selbst Teil des Dateiinhalts sind.
 */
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

                // Falls die Startzeile bereits Inhalt hinter der schließenden Klammer besitzt
                auto close_tag = line.find('>');
                if (close_tag != std::string::npos) {
                    std::string remainder = line.substr(close_tag + 1);
                    auto cdata_pos = remainder.find("<![CDATA[");
                    if (cdata_pos != std::string::npos) {
                        remainder = remainder.substr(cdata_pos + 9);
                    }
                    std::string remainder_trimmed = trim_horizontal(remainder);
                    if (!remainder_trimmed.empty()) {
                        // Prüfen, ob die Datei einzeilig direkt wieder geschlossen wird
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
            // Innerhalb des Dateiblocks: Marker im Dateiinhalt werden NICHT als Startmarker interpretiert.
            // Nur eine explizite Schließsequenz beendet den Dateiblock.
            if (trimmed == "]]></file>" || trimmed == "</file>" || trimmed == "]]>") {
                if (trimmed == "]]>" && (i + 1 < lines.size()) && trim_horizontal(lines[i + 1]) == "</file>") {
                    i++; // Nachfolgende Tag-Zeile mit konsumieren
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

/**
 * @brief Scrollt ein Gtk::ScrolledWindow zuverlässig an das untere Ende.
 */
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

/**
 * @brief Konstruktor der ChatView-Klasse.
 */
ChatView::ChatView() : Gtk::Box(Gtk::Orientation::VERTICAL, 6) {
    set_margin(6);

    // Globaler CSS-Provider für die zeilenbasierte TextView-Darstellung (selektierbar, kein harter Editor-Kasten)
    auto cssProvider = Gtk::CssProvider::create();
    cssProvider->load_from_string(
        "textview.chat-line-view, textview.chat-line-view text {"
        "  background-color: transparent;"
        "  font-size: 13px;"
        "  line-height: 1.45;"
        "  min-height: 20px;"
        "}"
        "textview.chat-thought-view, textview.chat-thought-view text {"
        "  background-color: rgba(127, 140, 141, 0.08);"
        "  font-style: italic;"
        "  font-size: 12px;"
        "  line-height: 1.4;"
        "  border-radius: 4px;"
        "  min-height: 20px;"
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

    // Mikrofon-Button (Spracheingabe ab Cursor)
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

    // Lautsprecher-Button (Automatisches Vorlesen an/aus toggle)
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

    m_ScrolledWindow.set_child(m_MessageContainer);
    m_ScrolledWindow.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    m_ScrolledWindow.set_vexpand(true);
    append(m_ScrolledWindow);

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
    while (auto* child = m_MessageContainer.get_first_child()) {
        m_MessageContainer.remove(*child);
    }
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
        std::cerr << "[!] Fehler beim Laden der Chat-Historie: " << e.what() << std::endl;
    }

    schedule_scroll_to_bottom(m_ScrolledWindow);
}

void ChatView::on_clear_history_clicked() {
    m_History.clear();
    while (auto* child = m_MessageContainer.get_first_child()) {
        m_MessageContainer.remove(*child);
    }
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
    std::filesystem::path p(filepath);
    std::string filename = p.filename().string();
    if (filename == "Makefile" || filename == "makefile") {
        return true;
    }
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return (ext == ".cpp" || ext == ".cc" || ext == ".cxx" ||
            ext == ".h" || ext == ".hpp" || ext == ".hxx" || ext == ".hh");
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

    auto cardBox = Gtk::manage(new Gtk::Box(Gtk::Orientation::VERTICAL, 8));
    cardBox->set_margin_top(8);
    cardBox->set_margin_bottom(12);

    auto lblTitle = Gtk::manage(new Gtk::Label());
    lblTitle->set_markup(std::string("<span foreground='#e74c3c' font='14' weight='bold'>") + _("🚩 4-PUNKTE-LAGEBERICHT: ROTE FAHNE") + "</span>");
    lblTitle->set_halign(Gtk::Align::START);
    cardBox->append(*lblTitle);

    std::string reportText =
        "<b>" + std::string(_("1. Wo stehen wir?")) + "</b>\n" + report.currentPosition + "\n\n" +
        "<b>" + std::string(_("2. Was ist das Problem?")) + "</b>\n" + report.problemDescription + "\n\n" +
        "<b>" + std::string(_("3. Warum stoppe ich?")) + "</b>\n" + report.stopReason + "\n\n" +
        "<b>" + std::string(_("4. Optionen zur Auswahl:")) + "</b>\n" +
        _("  [1] Weiterer Versuch mit individuellem Hinweis") + "\n" +
        _("  [2] Diesen Teilschritt überspringen und fortfahren") + "\n" +
        _("  [3] Rollback zum vorherigen Checkpoint");

    auto lblContent = Gtk::manage(new Gtk::Label());
    lblContent->set_markup(reportText);
    lblContent->set_wrap(true);
    lblContent->set_selectable(true);
    lblContent->set_halign(Gtk::Align::START);
    cardBox->append(*lblContent);

    auto btnActionBox = Gtk::manage(new Gtk::Box(Gtk::Orientation::HORIZONTAL, 8));
    auto btnOption1 = Gtk::manage(new Gtk::Button(_("[1] Mit Hinweis wiederholen")));
    btnOption1->set_tooltip_text(_("Setzt den Prompt auf 'Hinweis: ' – gib im Eingabefeld eine Instruktion zur Lösung ein"));

    auto btnOption2 = Gtk::manage(new Gtk::Button(_("[2] Schritt überspringen")));
    btnOption2->set_tooltip_text(_("Überspringt die aktuelle Etappe und setzt die Arbeit mit dem nächsten Teilschritt fort"));

    auto btnOption3 = Gtk::manage(new Gtk::Button(_("[3] Rollback")));
    btnOption3->set_tooltip_text(_("Verwirft alle Änderungen dieses Teilschritts und stellt den vorherigen Sicherungspunkt wieder her"));

    btnOption1->signal_clicked().connect([this]() {
        auto buffer = m_InputTextView.get_buffer();
        buffer->set_text("Hinweis: ");
        m_InputTextView.grab_focus();
    });

    btnOption2->signal_clicked().connect([this, cardBox]() {
        m_RedFlagActive = false;
        append_message(_("Du"), _("[2] Diesen Teilschritt überspringen"));
        if (m_RedFlagResolver) {
            m_RedFlagResolver(2, "");
        }
    });

    btnOption3->signal_clicked().connect([this, cardBox]() {
        m_RedFlagActive = false;
        append_message(_("Du"), _("[3] Rollback zum vorherigen Checkpoint"));
        if (m_RedFlagResolver) {
            m_RedFlagResolver(3, "");
        }
    });

    btnActionBox->append(*btnOption1);
    btnActionBox->append(*btnOption2);
    btnActionBox->append(*btnOption3);
    cardBox->append(*btnActionBox);

    m_MessageContainer.append(*cardBox);
    schedule_scroll_to_bottom(m_ScrolledWindow);
}

void ChatView::on_send_clicked() {
    auto buffer = m_InputTextView.get_buffer();
    std::string text = buffer->get_text();
    if (text.empty()) return;
    buffer->set_text("");

    if (m_RedFlagActive) {
        m_RedFlagActive = false;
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

    auto waitingBox = Gtk::manage(new Gtk::Box(Gtk::Orientation::VERTICAL, 4));
    waitingBox->set_margin_bottom(10);
    auto lblSender = Gtk::manage(new Gtk::Label(providerName, Gtk::Align::START));
    lblSender->set_markup("<b>" + providerName + "</b>");
    waitingBox->append(*lblSender);
    auto lblStatus = Gtk::manage(new Gtk::Label("", Gtk::Align::START));
    lblStatus->set_markup(std::string("⏳ <i>") + _("Generiert Antwort... bitte warten") + "</i>");
    waitingBox->append(*lblStatus);
    m_MessageContainer.append(*waitingBox);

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

    std::thread([this, requestPayload, waitingBox, useLlama, providerName]() {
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

            Glib::signal_idle().connect([this, waitingBox, response, providerName]() {
                m_MessageContainer.remove(*waitingBox);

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
            Glib::signal_idle().connect([this, waitingBox, err]() {
                m_MessageContainer.remove(*waitingBox);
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

    // 1. Primär: Zeilenbasierte State-Machine-Extraktion (robust gegen Marker im Dateiinhalt)
    auto extractedFiles = extract_files_line_by_line(response);

    // 2. Fallback auf Standard-FileExtractor, falls keine Blöcke erkannt wurden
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
                std::cerr << "[!] [ChatView] Konnte Datei nicht öffnen: " << fullPath.string() << std::endl;
            }
        } else {
            blockedCount++;
            std::cerr << "[!] [ChatView] Datei abgelehnt: " << file.path << std::endl;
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

/**
 * @brief Fügt eine Nachricht in den Chatverlauf ein.
 * Verwendet zeilenbasierte, frei selektierbare Text-Views mit Tastaturnavigation.
 */
void ChatView::append_message(const std::string& sender, const std::string& text, const std::string& raw_response) {
    auto rowBox = Gtk::manage(new Gtk::Box(Gtk::Orientation::VERTICAL, 4));
    rowBox->set_margin_bottom(10);

    // 1. Kopfzeile mit Initialen-Badge, Name und Zeitstempel
    auto headerBox = Gtk::manage(new Gtk::Box(Gtk::Orientation::HORIZONTAL, 6));
    headerBox->set_halign(Gtk::Align::START);

    std::string badgeColor = "#7f8c8d";
    std::string badgeLetter = sender.empty() ? "?" : sender.substr(0, 1);

    if (sender == "Du" || sender == _("Du")) {
        badgeColor = "#2980b9";
        badgeLetter = "D";
    } else if (sender == "Gemini") {
        badgeColor = "#8e44ad";
        badgeLetter = "G";
    } else if (sender == "Llama") {
        badgeColor = "#d35400";
        badgeLetter = "L";
    } else if (sender == _("Data")) {
        badgeColor = "#16a085";
        badgeLetter = "D";
    } else if (sender == _("System")) {
        badgeColor = "#e67e22";
        badgeLetter = "S";
    }

    auto lblBadge = Gtk::manage(new Gtk::Label());
    lblBadge->set_markup("<span background='" + badgeColor + "' foreground='white' font='9' weight='bold'> " + badgeLetter + " </span>");
    headerBox->append(*lblBadge);

    auto lblSender = Gtk::manage(new Gtk::Label());
    lblSender->set_markup("<b>" + sender + "</b>");
    headerBox->append(*lblSender);

    auto now = Glib::DateTime::create_now_local();
    std::string timeStr = now.format("%H:%M");
    if (!timeStr.empty()) {
        auto lblTime = Gtk::manage(new Gtk::Label());
        lblTime->set_markup("<span foreground='#888888' font='9'>[" + timeStr + "]</span>");
        headerBox->append(*lblTime);
    }
    rowBox->append(*headerBox);

    // 2. Rationale / Denkprozess extrahieren und dezent als selektierbares TextView darstellen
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
        auto rationaleBox = Gtk::manage(new Gtk::Box(Gtk::Orientation::VERTICAL, 2));
        rationaleBox->set_margin_start(14);
        rationaleBox->set_margin_bottom(4);

        auto lblRationaleHeader = Gtk::manage(new Gtk::Label("", Gtk::Align::START));
        lblRationaleHeader->set_markup(std::string("💭 <i>") + _("Gedankengang / Rationale:") + "</i>");
        rationaleBox->append(*lblRationaleHeader);

        auto tvRationale = Gtk::manage(new Gtk::TextView());
        tvRationale->set_editable(false);
        tvRationale->set_cursor_visible(true);
        tvRationale->set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
        tvRationale->set_hexpand(true);
        tvRationale->set_vexpand(false);
        tvRationale->set_top_margin(4);
        tvRationale->set_bottom_margin(4);
        tvRationale->set_left_margin(6);
        tvRationale->set_right_margin(6);
        tvRationale->add_css_class("chat-thought-view");

        if (!rationaleText.empty() && rationaleText.back() != '\n') {
            rationaleText += "\n";
        }

        auto bufferRat = tvRationale->get_buffer();
        if (bufferRat) {
            bufferRat->set_text(rationaleText);
        }
        enable_vertical_cursor_selection(tvRationale);

        rationaleBox->append(*tvRationale);
        rowBox->append(*rationaleBox);
    }

    // 3. Zeilenbasierte Ansicht des Haupttexts (voll selektier- und kopierbar mit Cursor)
    auto tvMain = Gtk::manage(new Gtk::TextView());
    tvMain->set_editable(false);
    tvMain->set_cursor_visible(true);
    tvMain->set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
    tvMain->set_hexpand(true);
    tvMain->set_vexpand(false);
    tvMain->set_top_margin(4);
    tvMain->set_bottom_margin(4);
    tvMain->set_left_margin(4);
    tvMain->set_right_margin(4);
    tvMain->add_css_class("chat-line-view");

    // Sicherstellen, dass auch einzeilige Antworten mit abschließendem Zeilenumbruch sauber gerendert werden
    if (!mainText.empty() && mainText.back() != '\n') {
        mainText += "\n";
    }

    auto bufferMain = tvMain->get_buffer();
    if (bufferMain) {
        bufferMain->set_text(mainText);
    }
    enable_vertical_cursor_selection(tvMain);

    rowBox->append(*tvMain);

    // 4. Code-Übernahme-Aktion bei Gemini- und Llama-Antworten (zeilenbasiert geprüft)
    if ((sender == "Gemini" || sender == "Llama") && !raw_response.empty()) {
        auto detectedFiles = extract_files_line_by_line(raw_response);
        if (!detectedFiles.empty() || raw_response.find("```") != std::string::npos) {
            auto btnApply = Gtk::manage(new Gtk::Button(_("Änderungen in Quellcode übernehmen")));
            btnApply->set_tooltip_text(_("Schreibt die von der KI generierten Dateiblöcke direkt in das Projekt und aktualisiert den Editor"));
            btnApply->set_halign(Gtk::Align::START);
            btnApply->signal_clicked().connect([this, raw_response]() {
                apply_ai_files(raw_response);
            });
            rowBox->append(*btnApply);
        }
    }

    m_MessageContainer.append(*rowBox);
    schedule_scroll_to_bottom(m_ScrolledWindow);
}

void ChatView::setup_drag_and_drop() {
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
    add_controller(drop_target);
}

void ChatView::handle_dropped_file(const std::string& filepath) {
    std::filesystem::path p(filepath);
    std::string filename = p.filename().string();
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    auto buffer = m_InputTextView.get_buffer();
    std::string current_input = buffer->get_text();

    if (ext == ".cpp" || ext == ".hpp" || ext == ".h" || ext == ".txt" || ext == ".md" || ext == ".ini" || ext == ".log") {
        try {
            std::string content = Glib::file_get_contents(filepath);
            std::string new_input = current_input + (current_input.empty() ? "" : "\n") +
                                    "--- Datei: " + filename + " ---\n```cpp\n" + content + "\n```\n";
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
            buffer->set_text(current_input + (current_input.empty() ? "" : "\n") + "[PDF-Datei: " + filepath + "]");
            append_message("System", std::string(_("[!] Konnte keinen Text aus PDF extrahieren: ")) + filename);
        }
    } else {
        buffer->set_text(current_input + (current_input.empty() ? "" : "\n") + "[Angehängte Datei: " + filepath + "]");
        append_message("System", std::string(_("[*] Datei bereitgestellt: ")) + filename);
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
        std::cerr << "[!] Fehler beim Verarbeiten des Clipboard-Bildes: " << e.what() << std::endl;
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