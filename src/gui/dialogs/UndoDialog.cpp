/**
 * @file UndoDialog.cpp
 * @brief Implementierung des Dialogfensters zur Auswahl von Rollback-Checkpoints und Ausführung von Undo.
 * @author Gerhard Dickmeis
 * @date 2026-03-30
 *
 * ================================================================================
 * LIZENZ- UND HAFTUNGSAUSSCHLUSS-VEREINBARUNG
 * ================================================================================
 *
 * Dieses Projekt ist freie Open-Source-Software, lizenziert unter den Bedingungen 
 * der MIT-Lizenz.
 *
 * WICHTIGER HINWEIS ZUM HAFTUNGSAUSSCHLUSS:
 * Die Bereitstellung dieser Software erfolgt unentgeltlich und "wie besehen" (AS IS).
 * Der Autor übernimmt keinerlei Gewährleistung oder Garantie für Richtigkeit,
 * Funktionsfähigkeit oder Vollständigkeit. Die Nutzung erfolgt auf eigenes Risiko.
 *
 * ================================================================================
 */
#include "gui/dialogs/UndoDialog.hpp"
#include "core/I18n.h"
#include "core/AgentExecutor.hpp"
#include "core/LogManager.h"
#include "IniConfig.hpp"
#include <giomm/file.h>
#include <filesystem>
#include <algorithm>
#include <vector>
#include <cctype>

namespace gui::dialogs {

namespace {

/**
 * @brief Prüft, ob ein Ordnername ein gültiger Checkpoint- bzw. Baseline-Containername ist.
 * Format: "YYYYMMDD_HHMMSS" oder "YYYYMMDD_HHMMSS_Baselinename" bzw. "YYYYMMDD_HHMM_Baselinename".
 */
bool isValidCheckpointName(const std::string& name) {
    if (name.length() < 13) return false;
    for (int i = 0; i < 8; ++i) {
        if (!std::isdigit(static_cast<unsigned char>(name[i]))) return false;
    }
    if (name[8] != '_') return false;
    for (int i = 9; i < 13; ++i) {
        if (!std::isdigit(static_cast<unsigned char>(name[i]))) return false;
    }
    return true;
}

/**
 * @brief Formatiert einen Checkpoint-/Baseline-Ordnernamen in eine lesbare Darstellung.
 * @param ts Der technische Ordnername.
 * @return Lesbare formatierte Datums-/Uhrzeit-Zeichenkette, ggf. mit Baselinename.
 */
std::string formatTimestamp(const std::string& ts) {
    if (ts.length() >= 15 && ts[8] == '_') {
        std::string y = ts.substr(0, 4);
        std::string m = ts.substr(4, 2);
        std::string d = ts.substr(6, 2);
        std::string hh = ts.substr(9, 2);
        std::string mm = ts.substr(11, 2);
        std::string ss = ts.substr(13, 2);
        std::string res = d + "." + m + "." + y + " " + hh + ":" + mm + ":" + ss;
        if (ts.length() > 16 && ts[15] == '_') {
            res += " [" + ts.substr(16) + "]";
        }
        return res;
    } else if (ts.length() >= 13 && ts[8] == '_') {
        std::string y = ts.substr(0, 4);
        std::string m = ts.substr(4, 2);
        std::string d = ts.substr(6, 2);
        std::string hh = ts.substr(9, 2);
        std::string mm = ts.substr(11, 2);
        std::string res = d + "." + m + "." + y + " " + hh + ":" + mm;
        if (ts.length() > 14 && ts[13] == '_') {
            res += " [" + ts.substr(14) + "]";
        }
        return res;
    }
    return ts;
}

} // anonymer Namespace

UndoDialog::UndoDialog(Gtk::Window& parent, const std::string& project_dir, UndoExecutedCallback on_undo_executed)
    : m_ProjectDir(project_dir), m_OnUndoExecuted(std::move(on_undo_executed)) {
    set_title(_("Projektstand wiederherstellen (Undo)"));
    set_modal(true);
    set_transient_for(parent);
    set_default_size(560, 380);

    m_MainBox.set_margin(12);
    set_child(m_MainBox);

    m_HeaderLabel.set_text(_("Wähle einen Sicherungspunkt aus, zu dem zurückgekehrt werden soll:"));
    m_HeaderLabel.set_halign(Gtk::Align::START);
    m_MainBox.append(m_HeaderLabel);

    m_TreeModel = Gtk::TreeStore::create(m_Columns);
    m_TreeView.set_model(m_TreeModel);
    m_TreeView.set_headers_visible(true);
    m_TreeView.set_tooltip_text(_("Sicherungspunkte: Zeile auswählen und 'Undo' klicken oder Enter/Doppelklick zum Wiederherstellen"));

    auto renderer_time = Gtk::manage(new Gtk::CellRendererText());
    int col_time_idx = m_TreeView.append_column(_("Zeitpunkt / Baseline"), *renderer_time);
    auto col_time = m_TreeView.get_column(col_time_idx - 1);
    if (col_time) {
        col_time->set_resizable(true);
        col_time->set_min_width(220);
        col_time->pack_start(*renderer_time, true);
        col_time->set_cell_data_func(*renderer_time, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (text_renderer) {
                text_renderer->property_text() = (*iter)[m_Columns.m_col_time];
                text_renderer->property_weight() = PANGO_WEIGHT_BOLD;
            }
        });
    }

    auto renderer_id = Gtk::manage(new Gtk::CellRendererText());
    int col_id_idx = m_TreeView.append_column(_("Sicherungs-ID"), *renderer_id);
    auto col_id = m_TreeView.get_column(col_id_idx - 1);
    if (col_id) {
        col_id->set_resizable(true);
        col_id->set_min_width(160);
        col_id->pack_start(*renderer_id, false);
        col_id->set_cell_data_func(*renderer_id, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (text_renderer) {
                text_renderer->property_text() = (*iter)[m_Columns.m_col_id];
                text_renderer->property_foreground() = "#888888";
            }
        });
    }

    auto renderer_details = Gtk::manage(new Gtk::CellRendererText());
    int col_det_idx = m_TreeView.append_column(_("Inhalt"), *renderer_details);
    auto col_det = m_TreeView.get_column(col_det_idx - 1);
    if (col_det) {
        col_det->set_resizable(true);
        col_det->pack_start(*renderer_details, false);
        col_det->set_cell_data_func(*renderer_details, [this](Gtk::CellRenderer* cell, const Gtk::TreeModel::const_iterator& iter) {
            if (!iter) return;
            auto text_renderer = dynamic_cast<Gtk::CellRendererText*>(cell);
            if (text_renderer) {
                text_renderer->property_text() = (*iter)[m_Columns.m_col_details];
                text_renderer->property_foreground() = "#4a90e2";
            }
        });
    }

    auto selection = m_TreeView.get_selection();
    selection->set_mode(Gtk::SelectionMode::SINGLE);
    selection->signal_changed().connect(sigc::mem_fun(*this, &UndoDialog::onSelectionChanged));
    m_TreeView.signal_row_activated().connect([this](const Gtk::TreeModel::Path&, Gtk::TreeViewColumn*) {
        executeUndo();
    });

    m_ScrolledWindow.set_child(m_TreeView);
    m_ScrolledWindow.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    m_ScrolledWindow.set_vexpand(true);
    m_ScrolledWindow.set_hexpand(true);
    m_MainBox.append(m_ScrolledWindow);

    m_StatusLabel.set_text(_("Keine Sicherungspunkte vorhanden."));
    m_StatusLabel.set_halign(Gtk::Align::START);
    m_StatusLabel.set_visible(false);
    m_MainBox.append(m_StatusLabel);

    m_BottomBox.set_margin_top(8);

    m_BtnDeleteAll.set_label(_("Alle Sicherungen löschen"));
    m_BtnDeleteAll.add_css_class("destructive-action");
    m_BtnDeleteAll.set_tooltip_text(_("Alle gesicherten Checkpoints unwiderruflich in den Papierkorb verschieben"));
    m_BtnDeleteAll.signal_clicked().connect(sigc::mem_fun(*this, &UndoDialog::onDeleteAllCheckpoints));

    auto spacer = Gtk::manage(new Gtk::Box());
    spacer->set_hexpand(true);

    m_BtnCancel.set_label(_("Abbrechen"));
    m_BtnCancel.set_tooltip_text(_("Undo-Dialog schließen ohne Änderungen"));
    m_BtnCancel.signal_clicked().connect([this]() {
        close();
    });

    m_BtnUndo.set_label(_("Undo"));
    m_BtnUndo.set_sensitive(false);
    m_BtnUndo.add_css_class("suggested-action");
    m_BtnUndo.set_tooltip_text(_("Projektstand auf den ausgewählten Checkpoint zurückrollen (neuere Backups werden verworfen)"));
    m_BtnUndo.signal_clicked().connect(sigc::mem_fun(*this, &UndoDialog::executeUndo));

    m_BottomBox.append(m_BtnDeleteAll);
    m_BottomBox.append(*spacer);
    m_BottomBox.append(m_BtnCancel);
    m_BottomBox.append(m_BtnUndo);
    m_MainBox.append(m_BottomBox);

    loadCheckpoints();
}

void UndoDialog::loadCheckpoints() {
    m_TreeModel->clear();

    std::filesystem::path bckRoot = std::filesystem::path(m_ProjectDir) / ".orchestrator" / "bck";
    std::vector<UndoCheckpointInfo> checkpoints;

    if (std::filesystem::exists(bckRoot) && std::filesystem::is_directory(bckRoot)) {
        for (const auto& entry : std::filesystem::directory_iterator(bckRoot)) {
            if (entry.is_directory()) {
                std::string folderName = entry.path().filename().string();
                if (isValidCheckpointName(folderName)) {
                    UndoCheckpointInfo info;
                    info.timestamp = folderName;
                    info.formatted_time = formatTimestamp(folderName);

                    std::string details;
                    if (std::filesystem::exists(entry.path() / "src")) details += "src";
                    if (std::filesystem::exists(entry.path() / "include")) {
                        if (!details.empty()) details += ", ";
                        details += "include";
                    }
                    if (std::filesystem::exists(entry.path() / "Makefile")) {
                        if (!details.empty()) details += ", ";
                        details += "Makefile";
                    }
                    info.details = details.empty() ? _("(leer)") : details;

                    checkpoints.push_back(std::move(info));
                }
            }
        }
    }

    // Absteigend chronologisch sortieren (neuester Checkpoint ganz oben)
    std::sort(checkpoints.begin(), checkpoints.end(), [](const UndoCheckpointInfo& a, const UndoCheckpointInfo& b) {
        return a.timestamp > b.timestamp;
    });

    if (checkpoints.empty()) {
        m_StatusLabel.set_text(_("Keine Sicherungspunkte (Checkpoints) in .orchestrator/bck vorhanden."));
        m_StatusLabel.set_visible(true);
        m_BtnUndo.set_sensitive(false);
        m_BtnDeleteAll.set_sensitive(false);
        return;
    }

    m_StatusLabel.set_visible(false);
    m_BtnDeleteAll.set_sensitive(true);

    for (const auto& cp : checkpoints) {
        auto iter = m_TreeModel->append();
        auto row = *iter;
        row[m_Columns.m_col_time] = cp.formatted_time;
        row[m_Columns.m_col_id] = cp.timestamp;
        row[m_Columns.m_col_details] = cp.details;
    }

    // Standardmäßig obersten (neuesten) Eintrag vorselektieren
    auto first = m_TreeModel->children().begin();
    if (first) {
        m_TreeView.get_selection()->select(first);
    }
}

void UndoDialog::onSelectionChanged() {
    auto selection = m_TreeView.get_selection();
    if (selection) {
        auto iter = selection->get_selected();
        m_BtnUndo.set_sensitive(static_cast<bool>(iter));
    } else {
        m_BtnUndo.set_sensitive(false);
    }
}

void UndoDialog::onDeleteAllCheckpoints() {
    std::filesystem::path bckRoot = std::filesystem::path(m_ProjectDir) / ".orchestrator" / "bck";
    if (std::filesystem::exists(bckRoot)) {
        try {
            auto gfile = Gio::File::create_for_path(bckRoot.string());
            if (gfile && gfile->query_exists()) {
                gfile->trash();
                core::LogManager::getInstance().logInfo(
                    _("Alle Rollback-Ordner in ") + bckRoot.string() + _(" wurden in den Papierkorb verschoben.")
                );
            }
        } catch (const Glib::Error& ge) {
            core::LogManager::getInstance().logWarning(
                _("Fehler beim Verschieben des Rollback-Ordners in den Papierkorb: ") + std::string(ge.what())
            );
        } catch (const std::exception& e) {
            core::LogManager::getInstance().logWarning(
                _("Fehler beim Verschieben des Rollback-Ordners in den Papierkorb: ") + std::string(e.what())
            );
        }
    }
    loadCheckpoints();
}

void UndoDialog::executeUndo() {
    auto selection = m_TreeView.get_selection();
    if (!selection) return;
    auto iter = selection->get_selected();
    if (!iter) return;

    Glib::ustring id_ustr = (*iter)[m_Columns.m_col_id];
    std::string selected_ts = id_ustr.raw();
    if (selected_ts.empty()) return;

    IniConfig config;
    AgentExecutor executor(m_ProjectDir, config);

    // 1. Rollback auf den gewählten Checkpoint ausführen (stellt src, include und Makefile wieder her)
    executor.rollback(selected_ts);

    // 2. Alle neueren Sicherungsordner (lexikografisch > selected_ts) in den Papierkorb verschieben
    std::filesystem::path bckRoot = std::filesystem::path(m_ProjectDir) / ".orchestrator" / "bck";
    size_t trashedCount = 0;
    if (std::filesystem::exists(bckRoot) && std::filesystem::is_directory(bckRoot)) {
        std::vector<std::filesystem::path> pathsToTrash;
        for (const auto& entry : std::filesystem::directory_iterator(bckRoot)) {
            if (entry.is_directory()) {
                std::string folderName = entry.path().filename().string();
                if (isValidCheckpointName(folderName)) {
                    if (folderName > selected_ts) {
                        pathsToTrash.push_back(entry.path());
                    }
                }
            }
        }
        for (const auto& p : pathsToTrash) {
            try {
                auto gfile = Gio::File::create_for_path(p.string());
                if (gfile && gfile->query_exists()) {
                    gfile->trash();
                    trashedCount++;
                }
            } catch (const Glib::Error& ge) {
                core::LogManager::getInstance().logWarning(
                    _("Konnte Ordner nicht in Papierkorb verschieben: ") + p.string() + " (" + ge.what() + ")"
                );
            } catch (const std::exception& e) {
                core::LogManager::getInstance().logWarning(
                    _("Fehler beim Verschieben in den Papierkorb: ") + p.string() + " (" + e.what() + ")"
                );
            }
        }
    }

    if (m_OnUndoExecuted) {
        m_OnUndoExecuted(selected_ts, trashedCount);
    }
    close();
}

} // namespace gui::dialogs
