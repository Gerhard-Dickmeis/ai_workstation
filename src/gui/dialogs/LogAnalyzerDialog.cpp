/**
 * @file LogAnalyzerDialog.cpp
 * @brief Implementierung des Log-Analyse-Dialogfensters für die GUI.
 */
#include "gui/dialogs/LogAnalyzerDialog.hpp"
#include "core/I18n.h"
#include "LogAnalyzer.hpp"
#include <gtkmm/filedialog.h>
#include <filesystem>

namespace gui::dialogs {

/**
 * @brief Konstruktor für den LogAnalyzerDialog.
 * 
 * Initialisiert die GUI-Komponenten des Analyse-Dialogs (Schaltflächen,
 * Textansicht, ScrolledWindow), verbindet die Signal-Handler für Benutzeraktionen
 * und führt direkt eine initiale Analyse des Live-Logs durch, falls ein Provider übergeben wurde.
 * 
 * @param parent Referenz auf das übergeordnete Elternfenster (für Modalität/Positionierung).
 * @param log_provider Callback-Funktion zur Bereitstellung des aktuellen Live-Log-Inhalts.
 */
LogAnalyzerDialog::LogAnalyzerDialog(Gtk::Window& parent, LiveLogProvider log_provider)
    : m_LogProvider(std::move(log_provider)) {
    set_title(_("Log-Analyse-Tool"));
    set_modal(true);
    set_transient_for(parent);
    set_default_size(750, 500);

    m_MainBox.set_margin(12);
    set_child(m_MainBox);

    m_BtnAnalyzeLive.set_label(_("Aktuelles Workstation-Log analysieren"));
    m_BtnAnalyzeLive.set_tooltip_text(_("Aktuell im Hauptfenster sichtbares Protokoll auswerten und Diagnosebericht erstellen"));
    m_BtnOpenFile.set_label(_("Log-Datei öffnen..."));
    m_BtnOpenFile.set_tooltip_text(_("Eine externe .log- oder Textdatei zur Diagnose und Fehlersuche auswählen"));
    m_TopBar.append(m_BtnAnalyzeLive);
    m_TopBar.append(m_BtnOpenFile);
    m_MainBox.append(m_TopBar);

    m_ScrolledWindow.set_vexpand(true);
    m_ScrolledWindow.set_hexpand(true);
    m_ScrolledWindow.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);

    m_ReportTextView.set_editable(false);
    m_ReportTextView.set_monospace(true);
    m_ReportTextView.set_tooltip_text(_("Statistische Auswertung und gefundene Fehler/Warnungen"));
    m_ScrolledWindow.set_child(m_ReportTextView);
    m_MainBox.append(m_ScrolledWindow);

    m_BottomBox.set_halign(Gtk::Align::END);
    m_BtnClose.set_label(_("Schließen"));
    m_BtnClose.set_tooltip_text(_("Log-Analyse-Dialog schließen"));
    m_BtnClose.signal_clicked().connect([this]() {
        close();
    });
    m_BottomBox.append(m_BtnClose);
    m_MainBox.append(m_BottomBox);

    m_BtnAnalyzeLive.signal_clicked().connect([this]() {
        if (m_LogProvider) {
            runAnalysis(m_LogProvider(), _("Workstation Live-Log"));
        }
    });

    m_BtnOpenFile.signal_clicked().connect([this]() {
        auto file_dialog = Gtk::FileDialog::create();
        file_dialog->set_title(_("Log-Datei auswählen"));
        try {
            auto cur_dir = Gio::File::create_for_path(std::filesystem::current_path().string());
            file_dialog->set_initial_folder(cur_dir);
        } catch (...) {}

        file_dialog->open(*this, [this, file_dialog](const Glib::RefPtr<Gio::AsyncResult>& result) {
            try {
                auto file = file_dialog->open_finish(result);
                if (file) {
                    std::string path = file->get_path();
                    LogAnalyzer analyzer;
                    auto summary = analyzer.analyze_file(path);
                    std::string report = analyzer.generate_report(summary, path);
                    m_ReportTextView.get_buffer()->set_text(report);
                }
            } catch (...) {}
        });
    });

    if (m_LogProvider) {
        runAnalysis(m_LogProvider(), _("Workstation Live-Log"));
    }
}

/**
 * @brief Führt eine statische Textanalyse durch und zeigt das Ergebnis in der Textansicht an.
 * 
 * Verwendet den LogAnalyzer, um Statistiken und Auffälligkeiten aus dem übergebenen
 * Log-String zu extrahieren, generiert einen lesbaren Bericht und setzt diesen
 * in den Textpuffer von m_ReportTextView ein.
 * 
 * @param content Der gesamte zu analysierende Log-Inhalt als String.
 * @param name Ein Bezeichner für die Datenquelle (z. B. Dateiname oder "Live-Log").
 */
void LogAnalyzerDialog::runAnalysis(const std::string& content, const std::string& name) {
    LogAnalyzer analyzer;
    auto summary = analyzer.analyze_string(content);
    std::string report = analyzer.generate_report(summary, name);
    m_ReportTextView.get_buffer()->set_text(report);
}

} // namespace gui::dialogs
