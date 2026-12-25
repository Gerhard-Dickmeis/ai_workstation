/**
 * @file MergeBranchDialog.cpp
 * @brief Implementierung des Dialogfensters zur Zusammenführung zweier beliebiger Git-Branches.
 * @author Gerhard Dickmeis
 * @date 2026-04-03
 */

#include "gui/dialogs/MergeBranchDialog.hpp"
#include "core/I18n.h"
#include <algorithm>

namespace gui::dialogs {

MergeBranchDialog::MergeBranchDialog(Gtk::Window& parent,
                                     const std::vector<std::string>& branches,
                                     const std::string& currentBranch,
                                     MergeCallback on_merge)
    : m_Callback(std::move(on_merge)),
      m_Branches(branches),
      m_CurrentBranch(currentBranch) {
    set_title(_("Branches zusammenführen (Git Merge)"));
    set_modal(true);
    set_transient_for(parent);
    set_default_size(440, 200);

    m_MainBox.set_margin(16);
    set_child(m_MainBox);

    m_HeaderLabel.set_text(_("Wähle Quell- und Ziel-Branch für die Zusammenführung aus:"));
    m_HeaderLabel.set_halign(Gtk::Align::START);
    m_MainBox.append(m_HeaderLabel);

    m_Grid.set_row_spacing(10);
    m_Grid.set_column_spacing(12);
    m_Grid.set_hexpand(true);

    m_LblSource.set_text(_("Von (Quell-Branch):"));
    m_LblSource.set_halign(Gtk::Align::START);

    m_LblTarget.set_text(_("Nach (Ziel-Branch):"));
    m_LblTarget.set_halign(Gtk::Align::START);

    std::vector<Glib::ustring> ustringBranches;
    for (const auto& b : m_Branches) {
        ustringBranches.push_back(b);
    }

    auto modelSource = Gtk::StringList::create(ustringBranches);
    auto modelTarget = Gtk::StringList::create(ustringBranches);

    m_DropdownSource.set_model(modelSource);
    m_DropdownSource.set_hexpand(true);
    m_DropdownSource.set_tooltip_text(_("Quell-Branch auswählen, dessen Commits gemerged werden sollen"));

    m_DropdownTarget.set_model(modelTarget);
    m_DropdownTarget.set_hexpand(true);
    m_DropdownTarget.set_tooltip_text(_("Ziel-Branch auswählen, in den die Änderungen integriert werden"));

    // Sinnvolle Vorbelegung ermitteln:
    // Standard: vom aktiven Branch nach main.
    // Falls aktiver Branch bereits main ist: einen anderen Branch als Quelle wählen nach main.
    guint defaultSourceIdx = 0;
    guint defaultTargetIdx = 0;

    auto itCurrent = std::find(m_Branches.begin(), m_Branches.end(), m_CurrentBranch);
    auto itMain = std::find(m_Branches.begin(), m_Branches.end(), "main");
    if (itMain == m_Branches.end()) {
        itMain = std::find(m_Branches.begin(), m_Branches.end(), "master");
    }

    if (itMain != m_Branches.end()) {
        defaultTargetIdx = static_cast<guint>(std::distance(m_Branches.begin(), itMain));
    }

    if (itCurrent != m_Branches.end()) {
        defaultSourceIdx = static_cast<guint>(std::distance(m_Branches.begin(), itCurrent));
    }

    // Wenn Quelle und Ziel beide auf main fallen (da aktiver Branch == main):
    if (defaultSourceIdx == defaultTargetIdx && m_Branches.size() > 1) {
        for (size_t i = 0; i < m_Branches.size(); ++i) {
            if (i != defaultTargetIdx) {
                defaultSourceIdx = static_cast<guint>(i);
                break;
            }
        }
    }

    m_DropdownSource.set_selected(defaultSourceIdx);
    m_DropdownTarget.set_selected(defaultTargetIdx);

    m_Grid.attach(m_LblSource, 0, 0, 1, 1);
    m_Grid.attach(m_DropdownSource, 1, 0, 1, 1);
    m_Grid.attach(m_LblTarget, 0, 1, 1, 1);
    m_Grid.attach(m_DropdownTarget, 1, 1, 1, 1);

    m_MainBox.append(m_Grid);

    m_ValidationLabel.set_halign(Gtk::Align::START);
    m_ValidationLabel.add_css_class("error");
    m_MainBox.append(m_ValidationLabel);

    m_BtnBox.set_halign(Gtk::Align::END);
    m_BtnBox.set_margin_top(12);

    m_BtnCancel.set_label(_("Abbrechen"));
    m_BtnCancel.set_tooltip_text(_("Merge-Vorgang abbrechen"));
    m_BtnCancel.signal_clicked().connect([this]() {
        close();
    });

    m_BtnMerge.set_label(_("Zusammenführen (Merge)"));
    m_BtnMerge.add_css_class("suggested-action");
    m_BtnMerge.set_tooltip_text(_("Git-Merge zwischen den gewählten Branches ausführen"));
    m_BtnMerge.signal_clicked().connect(sigc::mem_fun(*this, &MergeBranchDialog::onMergeClicked));

    m_BtnBox.append(m_BtnCancel);
    m_BtnBox.append(m_BtnMerge);
    m_MainBox.append(m_BtnBox);

    m_DropdownSource.property_selected().signal_changed().connect(
        sigc::mem_fun(*this, &MergeBranchDialog::validateSelection)
    );
    m_DropdownTarget.property_selected().signal_changed().connect(
        sigc::mem_fun(*this, &MergeBranchDialog::validateSelection)
    );

    validateSelection();
}

void MergeBranchDialog::validateSelection() {
    guint srcIdx = m_DropdownSource.get_selected();
    guint tgtIdx = m_DropdownTarget.get_selected();

    if (m_Branches.empty()) {
        m_ValidationLabel.set_text(_("Keine Branches verfügbar."));
        m_BtnMerge.set_sensitive(false);
        return;
    }

    if (srcIdx >= m_Branches.size() || tgtIdx >= m_Branches.size()) {
        m_ValidationLabel.set_text(_("Ungültige Auswahl."));
        m_BtnMerge.set_sensitive(false);
        return;
    }

    const std::string& srcName = m_Branches[srcIdx];
    const std::string& tgtName = m_Branches[tgtIdx];

    if (srcName == tgtName) {
        m_ValidationLabel.set_text(_("Quell- und Ziel-Branch dürfen nicht identisch sein."));
        m_BtnMerge.set_sensitive(false);
    } else {
        m_ValidationLabel.set_text("");
        m_BtnMerge.set_sensitive(true);
    }
}

void MergeBranchDialog::onMergeClicked() {
    guint srcIdx = m_DropdownSource.get_selected();
    guint tgtIdx = m_DropdownTarget.get_selected();

    if (srcIdx < m_Branches.size() && tgtIdx < m_Branches.size()) {
        std::string src = m_Branches[srcIdx];
        std::string tgt = m_Branches[tgtIdx];

        if (src != tgt && m_Callback) {
            m_Callback(src, tgt);
        }
    }
    close();
}

} // namespace gui::dialogs
