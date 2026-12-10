/**
 * @file LicenseDialog.cpp
 * @brief Implementierung des Lizenz- und Haftungsausschluss-Dialogs.
 */
#include "gui/dialogs/LicenseDialog.hpp"
#include "core/I18n.h"

namespace gui::dialogs {

namespace {

/**
 * @brief Statischer Volltext der Lizenz- und Haftungsausschlussvereinbarung (deutsch & englisch).
 */
const char* const kLicenseText =
    "===============================================================================\n"
    "LIZENZ- UND HAFTUNGSAUSSCHLUSS-VEREINBARUNG\n"
    "===============================================================================\n\n"
    "Dieses Projekt ist freie Open-Source-Software, lizenziert unter den Bedingungen \n"
    "der MIT-Lizenz (siehe unten).\n\n"
    "WICHTIGER HINWEIS ZUM HAFTUNGSAUSSCHLUSS (DEUTSCH):\n"
    "Die Bereitstellung dieser Software erfolgt unentgeltlich und \"wie besehen\" \n"
    "(AS IS). Der Autor bzw. die Urheberrechtsinhaber übernehmen keinerlei \n"
    "Gewährleistung oder Garantie für die Richtigkeit, Funktionsfähigkeit, \n"
    "Sicherheit oder Vollständigkeit der Software. \n\n"
    "Die Nutzung dieser Software erfolgt auf eigenes Risiko des Anwenders. Jegliche \n"
    "Haftung des Autors für direkte, indirekte, zufällige, besondere oder Folgeschäden \n"
    "(einschließlich, aber nicht beschränkt auf Datenverlust, Betriebsunterbrechung, \n"
    "Systemausfälle oder finanzielle Verluste), die aus der Installation, Nutzung \n"
    "oder Unfähigkeit zur Nutzung dieser Software entstehen, ist im größtmöglichen \n"
    "gesetzlich zulässigen Umfang vollständig ausgeschlossen.\n\n"
    "===============================================================================\n"
    "MIT LICENSE (CANONICAL TEXT)\n"
    "===============================================================================\n\n"
    "Copyright (c) 2026 Gerhard\n\n"
    "Permission is hereby granted, free of charge, to any person obtaining a copy\n"
    "of this software and associated documentation files (the \"Software\"), to deal\n"
    "in the Software without restriction, including without limitation the rights\n"
    "to use, copy, modify, merge, publish, distribute, sublicense, and/or sell\n"
    "copies of the Software, and to permit persons to whom the Software is\n"
    "furnished to do so, subject to the following conditions:\n\n"
    "The above copyright notice and this permission notice shall be included in all\n"
    "copies or substantial portions of the Software.\n\n"
    "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR\n"
    "IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,\n"
    "FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE\n"
    "AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER\n"
    "LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,\n"
    "OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE\n"
    "SOFTWARE.";

} // namespace

/**
 * @brief Konstruiert den Lizenzdialog und initialisiert alle grafischen Komponenten.
 *
 * Konfiguriert das Fenster als modal bezüglich des Elternfensters, platziert das
 * scrollbare Textfeld im Monospace-Modus für den Lizenztext und richtet die
 * Schaltfläche zum Schließen ein.
 *
 * @param parent Referenz auf das übergeordnete GTK-Hauptfenster.
 */
LicenseDialog::LicenseDialog(Gtk::Window& parent) {
    set_title(_("Lizenz und Haftungsausschluss"));
    set_modal(true);
    set_transient_for(parent);
    set_default_size(720, 520);

    m_MainBox.set_margin(12);
    set_child(m_MainBox);

    m_ScrolledWindow.set_vexpand(true);
    m_ScrolledWindow.set_hexpand(true);
    m_ScrolledWindow.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);

    m_TextView.set_editable(false);
    m_TextView.set_monospace(true);
    m_TextView.set_tooltip_text(_("Volltext der MIT-Lizenz und des Haftungsausschlusses"));
    m_TextView.get_buffer()->set_text(kLicenseText);

    m_ScrolledWindow.set_child(m_TextView);
    m_MainBox.append(m_ScrolledWindow);

    m_BottomBox.set_halign(Gtk::Align::END);
    m_BtnClose.set_label(_("Schließen"));
    m_BtnClose.set_tooltip_text(_("Lizenzdialog schließen"));
    m_BtnClose.signal_clicked().connect([this]() {
        close();
    });
    m_BottomBox.append(m_BtnClose);
    m_MainBox.append(m_BottomBox);
}

} // namespace gui::dialogs