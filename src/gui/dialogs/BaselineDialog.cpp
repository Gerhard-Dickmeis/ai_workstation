/**
 * @file BaselineDialog.cpp
 * @brief Implementierung des Dialogfensters zur Benennung und Erstellung einer Sourcecode-Baseline.
 * @author Gerhard Dickmeis
 * @date 2026-04-01
 */
#include "gui/dialogs/BaselineDialog.hpp"
#include "core/I18n.h"

namespace gui::dialogs {

BaselineDialog::BaselineDialog(Gtk::Window& parent, BaselineCreatedCallback on_created)
    : m_Callback(std::move(on_created)) {
    set_title(_("Baseline erstellen"));
    set_modal(true);
    set_transient_for(parent);
    set_default_size(420, 140);

    m_MainBox.set_margin(16);
    set_child(m_MainBox);

    m_Label.set_text(_("Name der Baseline eingeben:"));
    m_Label.set_halign(Gtk::Align::START);
    m_MainBox.append(m_Label);

    m_Entry.set_placeholder_text(_("z. B. Milestone_1 oder Release_Candidate"));
    m_Entry.set_tooltip_text(_("Eindeutigen Bezeichner für diese Code-Baseline eingeben (z. B. Milestone_1)"));
    m_Entry.set_activates_default(true);
    m_MainBox.append(m_Entry);

    m_BtnBox.set_halign(Gtk::Align::END);
    m_BtnBox.set_margin_top(10);

    m_BtnCancel.set_label(_("Abbrechen"));
    m_BtnCancel.set_tooltip_text(_("Erstellung der Baseline abbrechen"));
    m_BtnCancel.signal_clicked().connect([this]() {
        close();
    });

    m_BtnCreate.set_label(_("Baseline erstellen"));
    m_BtnCreate.set_tooltip_text(_("Snapshot des aktuellen Quellcodes und Makefiles als Rollback-Baseline sichern"));
    m_BtnCreate.add_css_class("suggested-action");

    auto executeCreate = [this]() {
        std::string name = m_Entry.get_text();
        if (!name.empty() && m_Callback) {
            m_Callback(name);
        }
        close();
    };

    m_BtnCreate.signal_clicked().connect(executeCreate);
    m_Entry.signal_activate().connect(executeCreate);

    m_BtnBox.append(m_BtnCancel);
    m_BtnBox.append(m_BtnCreate);
    m_MainBox.append(m_BtnBox);
}

} // namespace gui::dialogs
