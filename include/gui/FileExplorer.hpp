/**
 * @file FileExplorer.hpp
 * @brief Deklaration der Klasse FileExplorer für die Projektbaum- und Dateinavigation mit Git-Statusindikatoren.
 * @author Gerhard
 */

#pragma once

#include <gtkmm.h>
#include <string>
#include <vector>
#include <functional>
#include <set>
#include <unordered_map>
#include <giomm/filemonitor.h>
#include "core/GitController.hpp"

/**
 * @class FileExplorer
 * @brief Scrollbare Baumansicht (TreeView) zur hierarchischen Anzeige und Verwaltung des Projektverzeichnisses.
 *
 * Unterstützt Datei- und Ordneroperationen (Erstellen, Umbenennen, Löschen, Kopieren, Verschieben),
 * Drag-and-Drop, Dateisystemüberwachung, Kontextmenüs sowie visuelle Git-Statusindikatoren.
 */
class FileExplorer : public Gtk::ScrolledWindow {
public:
    /**
     * @brief Konstruktor der FileExplorer-Klasse.
     * Initialisiert TreeView, Spalten, Drag & Drop sowie Kontextmenüs.
     */
    FileExplorer();

    /**
     * @brief Virtueller Destruktor.
     * Beendet aktive Verzeichnisüberwachungen.
     */
    virtual ~FileExplorer();

    /**
     * @brief Setzt das Basisverzeichnis für den Datei-Explorer.
     * @param path Absoluter oder relativer Verzeichnispfad.
     */
    void set_root_path(const std::string& path);

    /**
     * @brief Registriert die Callback-Funktion beim Aktivieren/Auswählen einer Datei.
     * @param callback Zu rufende Funktion mit dem Pfad der ausgewählten Datei.
     */
    void set_on_file_selected(std::function<void(const std::string&)> callback);

    /**
     * @brief Registriert die Callback-Funktion zur Anforderung einer Git-Diff-Anzeige für eine Datei.
     * @param callback Zu rufende Funktion mit dem Pfad der Datei.
     */
    void set_on_diff_requested(std::function<void(const std::string&)> callback);

    /**
     * @brief Markiert eine Datei optisch als modifiziert ("touched").
     * @param filepath Pfad der geänderten Datei.
     */
    void mark_file_touched(const std::string& filepath);

    /**
     * @brief Entfernt alle "touched"-Markierungen im Projektbaum.
     */
    void clear_touched_files();

    /**
     * @brief Aktualisiert den gesamten Verzeichnisbaum unter Beibehaltung des Aufklappzustands.
     */
    void refresh_tree();

    /**
     * @brief Aktualisiert den internen Git-Statuscache für Dateien und Verzeichnisse.
     */
    void refresh_git_status();

    /**
     * @brief Liefert Zugriff auf den internen GitController.
     * @return Referenz auf GitController.
     */
    core::GitController& get_git_controller() { return m_GitController; }

    /**
     * @brief Liefert Zugriff auf den internen GitController (const).
     * @return Konstante Referenz auf GitController.
     */
    const core::GitController& get_git_controller() const { return m_GitController; }

    /**
     * @brief Registriert die Callback-Funktion bei Datei- oder Verzeichnisinhaltsänderungen.
     * @param callback Zu rufende parameterlose Funktion bei Modifikationen im Verzeichnisbaum.
     */
    void set_on_content_changed(std::function<void()> callback);
    
private:
    /**
     * @struct ModelColumns
     * @brief Spaltendefinition für das Gtk::TreeStore-Datenmodell.
     */
    struct ModelColumns : public Gtk::TreeModel::ColumnRecord {
        ModelColumns() {
            add(m_col_name);
            add(m_col_path);
            add(m_col_is_file);
            add(m_col_is_parent_link);
            add(m_col_touched);
            add(m_col_timestamp);
            add(m_col_size);
            add(m_col_git_status);
            add(m_col_git_desc);
        }
        Gtk::TreeModelColumn<Glib::ustring> m_col_name;           ///< Anzeigename des Eintrags
        Gtk::TreeModelColumn<Glib::ustring> m_col_path;           ///< Vollständiger Dateipfad
        Gtk::TreeModelColumn<bool> m_col_is_file;                 ///< Flag, ob Eintrag eine reguläre Datei ist
        Gtk::TreeModelColumn<bool> m_col_is_parent_link;          ///< Flag für ".." (übergeordnetes Verzeichnis)
        Gtk::TreeModelColumn<bool> m_col_touched;                 ///< Flag für geänderte Dateien
        Gtk::TreeModelColumn<Glib::ustring> m_col_timestamp;      ///< Formatierter Änderungszeitstempel
        Gtk::TreeModelColumn<Glib::ustring> m_col_size;           ///< Formatierte Dateigröße
        Gtk::TreeModelColumn<Glib::ustring> m_col_git_status;     ///< Git Status-Kürzel (M, A, ?, D, •)
        Gtk::TreeModelColumn<Glib::ustring> m_col_git_desc;       ///< Ausgeschriebener Status
    };

    ModelColumns m_Columns;                                       ///< Spaltendefinitionen für das TreeModel
    Glib::RefPtr<Gtk::TreeStore> m_TreeModel;                     ///< Datenmodell (TreeStore) für hierarchische Verzeichnisstrukturen
    Gtk::TreeView m_TreeView;                                     ///< TreeView-Widget zur Darstellung des Verzeichnisbaums

    Gtk::TreeViewColumn* m_ColName = nullptr;                     ///< Spalte 0: Projektstruktur / Name
    Gtk::TreeViewColumn* m_ColGit = nullptr;                      ///< Spalte 1: Git-Status
    Gtk::TreeViewColumn* m_ColTime = nullptr;                     ///< Spalte 2: Geändert am
    Gtk::TreeViewColumn* m_ColSize = nullptr;                     ///< Spalte 3: Größe
    bool m_IsLoadingColumns = false;                              ///< Verhindert rekursives Speichern beim Laden der Spaltenreihenfolge

    std::string m_RootPath;                                       ///< Aktuelles Basisverzeichnis des Datei-Explorers
    std::function<void(const std::string&)> m_OnFileSelected;     ///< Callback beim Auswählen/Öffnen einer Datei
    std::function<void(const std::string&)> m_OnDiffRequested;    ///< Callback bei Git-Diff-Anforderung
    std::vector<Glib::RefPtr<Gio::FileMonitor>> m_DirectoryMonitors; ///< Aktive Dateisystemmonitore für Verzeichnisse
    std::set<std::string> m_TouchedFiles;                         ///< Menge der als modifiziert markierten Dateipfade

    core::GitController m_GitController;                          ///< GitController zur Statusermittlung
    std::unordered_map<std::string, core::GitFileStatus> m_GitFileStatusMap; ///< Schneller Lookup von Pfad zu GitFileStatus
    std::set<std::string> m_GitModifiedDirs;                      ///< Verzeichnisse, die geänderte Unterdateien enthalten

    std::vector<std::string> m_CopiedPaths;                       ///< Liste der in die Zwischenablage kopierten Pfade
    std::vector<std::string> m_CutPaths;                          ///< Liste der zum Verschieben ausgeschnittenen Pfade
    bool m_IsCutOperation = false;                                ///< Flag, ob die aktuelle Zwischenablage-Operation ein Ausschneiden ist
    bool m_RefreshPending = false;                                ///< Verhindert Mehrfach-Refresh-Crashs
    Gtk::PopoverMenu* m_PopoverMenu = nullptr;                    ///< Kontextmenü-Popover für Aktionen
    Glib::RefPtr<Gio::SimpleActionGroup> m_ActionGroup;           ///< Aktionsgruppe für Menü- und Tastaturaktionen
    std::vector<std::string> m_ContextMenuTargetPaths;            ///< Ausgewählte Zielpfade für Kontextmenüaktionen
    Gtk::Popover m_ContextMenu;                                   ///< Popover-Container für das Kontextmenü

    /**
     * @brief Ermittelt den vollständigen Pfad zur anzuwendenden projekt.ini Datei.
     * @return Absoluter oder relativer Dateipfad.
     */
    std::string get_ini_path() const;

    /**
     * @brief Speichert die aktuelle Spaltenreihenfolge und Spaltenbreiten in der projekt.ini.
     */
    void save_column_order_to_ini();

    /**
     * @brief Lädt die Spaltenreihenfolge und Spaltenbreiten aus der projekt.ini und wendet sie auf den TreeView an.
     */
    void load_column_order_from_ini();

    /**
     * @brief Befüllt den TreeView rekursiv mit Verzeichnisinhalten.
     * @param directory_path Zu durchsuchender Pfad.
     * @param parent_iter Übergeordneter Baumknoten-Iterator.
     */
    void populate_tree(const std::string& directory_path, const Gtk::TreeModel::iterator& parent_iter);

    /**
     * @brief Signal-Handler beim Doppelklick oder Aktivieren einer Zeile.
     * @param path Pfad im TreeModel.
     * @param column Ausgewählte Spalte.
     */
    void on_row_activated(const Gtk::TreeModel::Path& path, Gtk::TreeViewColumn* column);

    /**
     * @brief Richtet Verzeichnisüberwachungen rekursiv für Unterordner ein.
     * @param directory_path Zu überwachender Basispfad.
     */
    void setup_recursive_monitor(const std::string& directory_path);

    /**
     * @brief Signal-Handler für Dateisystemänderungen über Gio::FileMonitor.
     * @param file Betroffene Datei/Ordner.
     * @param other_file Zweite betroffene Datei (z. B. bei Umbenennung).
     * @param event_type Art des Datei-Ereignisses.
     */
    void on_directory_changed(const Glib::RefPtr<Gio::File>& file, const Glib::RefPtr<Gio::File>& other_file, Gio::FileMonitor::Event event_type);

    /**
     * @brief Formatiert eine Bytezahl in lesbare Einheiten (B, KB, MB).
     * @param size_bytes Dateigröße in Bytes.
     * @return Formatierter String.
     */
    std::string format_file_size(uint64_t size_bytes);

    /**
     * @brief Speichert rekursiv alle aktuell aufgeklappten Verzeichnisknoten.
     * @param parent_path Aktueller Elternknoten-Pfad.
     * @param expanded_paths Vektor, in dem geöffnete Pfade gesammelt werden.
     */
    void save_expanded_state(const Gtk::TreeModel::Path& parent_path, std::vector<Gtk::TreeModel::Path>& expanded_paths);

    /**
     * @brief Stellt den Aufklappzustand von Verzeichnisknoten wieder her.
     * @param expanded_paths Liste der aufzuklappenden Pfade.
     */
    void restore_expanded_state(const std::vector<Gtk::TreeModel::Path>& expanded_paths);

    /**
     * @brief Richtet das Aktionsmodell für das Kontextmenü ein.
     */
    void setup_context_menu();

    /**
     * @brief Signal-Handler für Rechtsklick-Gesten auf Zeilen des Baumes.
     * @param n_press Klickanzahl.
     * @param x X-Koordinate des Klicks.
     * @param y Y-Koordinate des Klicks.
     */
    void on_right_click_gesture(int n_press, double x, double y);

    /**
     * @brief Öffnet die Datei über den registrierten Callback.
     * @param filepath Vollständiger Dateipfad.
     */
    void execute_open(const std::string& filepath);

    /**
     * @brief Kopiert die ausgewählten Dateien/Ordner in die Zwischenablage.
     */
    void execute_copy();

    /**
     * @brief Schneidet die ausgewählten Dateien/Ordner für eine Verschiebe-Operation aus.
     */
    void execute_cut();

    /**
     * @brief Fügt die zuvor kopierten oder ausgeschnittenen Dateien am aktuellen Ort ein.
     */
    void execute_paste();

    /**
     * @brief Initialisiert Drag & Drop für Dateiverschiebungen und -importe.
     */
    void setup_drag_and_drop();

    /**
     * @brief Öffnet einen Dialog zur Erstellung einer neuen Datei.
     * @param parent_dir Zielverzeichnis.
     */
    void execute_new_file(const std::string& parent_dir);

    /**
     * @brief Öffnet einen Dialog zur Erstellung eines neuen Ordners.
     * @param parent_dir Zielverzeichnis.
     */
    void execute_new_folder(const std::string& parent_dir);

    /**
     * @brief Öffnet einen Datei-Speichern-Dialog für ein Artefakt.
     * @param filepath Pfad der Quelldatei.
     */
    void execute_save_as(const std::string& filepath);

    /**
     * @brief Öffnet einen Dialog zur Umbenennung einer Datei oder eines Ordners.
     * @param filepath Pfad des umzubenennenden Eintrags.
     */
    void execute_rename(const std::string& filepath);

    /**
     * @brief Löscht eine einzelne Datei oder ein Verzeichnis.
     * @param filepath Zu löschender Pfad.
     */
    void execute_delete(const std::string& filepath);

    /**
     * @brief Löscht mehrere ausgewählte Dateien oder Verzeichnisse.
     * @param filepaths Liste der zu löschenden Pfade.
     */
    void execute_delete_multiple(const std::vector<std::string>& filepaths);

    std::function<void()> m_OnContentChanged;                      ///< Callback-Funktion bei Datei- oder Verzeichnisinhaltsänderungen
};
