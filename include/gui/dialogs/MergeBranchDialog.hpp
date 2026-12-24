#pragma once

#include <gtkmm/window.h>
#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/dropdown.h>
#include <gtkmm/button.h>
#include <gtkmm/grid.h>
#include <gtkmm/stringlist.h>
#include <string>
#include <vector>
#include <functional>

/**
 * @file MergeBranchDialog.hpp
 * @brief Deklaration des Dialogfensters zur Zusammenführung (Merge) zweier beliebiger Git-Branches.
 * @author Gerhard Dickmeis
 * @date 2026-04-03
 */

namespace gui::dialogs {

/**
 * @class MergeBranchDialog
 * @brief Modaler Dialog zur interaktiven Auswahl von Quell- und Ziel-Branch für einen Git-Merge.
 */
class MergeBranchDialog : public Gtk::Window {
public:
    using MergeCallback = std::function<void(const std::string& sourceBranch, const std::string& targetBranch)>;

    /**
     * @brief Konstruktor für den MergeBranchDialog.
     * @param parent Übergeordnetes Hauptfenster.
     * @param branches Liste aller verfügbaren lokalen Branches.
     * @param currentBranch Name des gegenwärtig aktiven Branches.
     * @param on_merge Callback-Funktion bei Ausführung des Merge.
     */
    MergeBranchDialog(Gtk::Window& parent,
                      const std::vector<std::string>& branches,
                      const std::string& currentBranch,
                      MergeCallback on_merge = nullptr);

    /**
     * @brief Standard-Destruktor.
     */
    ~MergeBranchDialog() override = default;

private:
    void validateSelection();
    void onMergeClicked();

    MergeCallback m_Callback;
    std::vector<std::string> m_Branches;
    std::string m_CurrentBranch;

    Gtk::Box m_MainBox{Gtk::Orientation::VERTICAL, 12};
    Gtk::Label m_HeaderLabel;
    Gtk::Grid m_Grid;
    Gtk::Label m_LblSource;
    Gtk::Label m_LblTarget;
    Gtk::DropDown m_DropdownSource;
    Gtk::DropDown m_DropdownTarget;
    Gtk::Label m_ValidationLabel;
    Gtk::Box m_BtnBox{Gtk::Orientation::HORIZONTAL, 10};
    Gtk::Button m_BtnCancel;
    Gtk::Button m_BtnMerge;
};

} // namespace gui::dialogs
