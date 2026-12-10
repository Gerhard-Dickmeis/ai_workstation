#pragma once

#include <gtkmm/window.h>
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/textview.h>
#include <string>
#include <functional>

/**
 * @file LogAnalyzerDialog.hpp
 * @brief Deklaration des Dialogfensters zur Analyse von Workstation-Logs.
 */

namespace gui::dialogs {

/**
 * @class LogAnalyzerDialog
 * @brief Dialog zur Analyse des Live-Workstation-Logs oder externer Logdateien.
 *
 * Ermöglicht die statistische und diagnostische Auswertung der aktuellen
 * Log-Ausgaben der Workstation sowie das Laden und Analysieren externer Log-Dateien.
 */
class LogAnalyzerDialog : public Gtk::Window {
public:
    /**
     * @brief Callback-Typ zur dynamischen Abfrage des aktuellen Live-Log-Inhalts.
     * @return Ein String, der den gesamten aktuellen Log-Puffer repräsentiert.
     */
    using LiveLogProvider = std::function<std::string()>;

    /**
     * @brief Konstruiert einen neuen Log-Analyse-Dialog.
     * @param parent Das übergeordnete Fenster (Parent-Window), an das dieser Dialog gebunden wird.
     * @param log_provider Callback zur Abfrage der Live-Log-Daten aus der Workstation.
     */
    LogAnalyzerDialog(Gtk::Window& parent, LiveLogProvider log_provider);

    /**
     * @brief Standard-Destruktor.
     */
    ~LogAnalyzerDialog() override = default;

private:
    /**
     * @brief Führt die Log-Analyse für den übergebenen Text aus und stellt den Bericht dar.
     * @param content Der zu analysierende Log-Inhalt.
     * @param name Name oder Quelle des Logs (z. B. Dateiname oder "Live-Log").
     */
    void runAnalysis(const std::string& content, const std::string& name);

    LiveLogProvider m_LogProvider; ///< Funktions-Callback zum Abrufen des Live-Logs.

    Gtk::Box m_MainBox{Gtk::Orientation::VERTICAL, 10};                    ///< Haupt-Container für das vertikale Layout.
    Gtk::Box m_TopBar{Gtk::Orientation::HORIZONTAL, 8};                    ///< Obere Leiste mit Aktionsschaltflächen.
    // ToDo: Internationalisierung
    Gtk::Button m_BtnAnalyzeLive{"Aktuelles Workstation-Log analysieren"}; ///< Schaltfläche zur Analyse des aktuellen Logs.
    Gtk::Button m_BtnOpenFile{"Log-Datei öffnen..."};                      ///< Schaltfläche zum Öffnen einer externen Logdatei via Dateidialog.

    Gtk::ScrolledWindow m_ScrolledWindow;                                  ///< Scroll-Container für den Analysebericht.
    Gtk::TextView m_ReportTextView;                                        ///< Textansicht zur formatierten Darstellung des Berichts.

    Gtk::Box m_BottomBox{Gtk::Orientation::HORIZONTAL, 10};                ///< Unterer Container für Dialog-Steuerelemente.
    Gtk::Button m_BtnClose{"Schließen"};                                   ///< Schaltfläche zum Schließen des Dialogs.
};

} // namespace gui::dialogs