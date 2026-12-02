#pragma once

/**
 * @file ProjectManager.hpp
 * @brief Deklaration des ProjectManagers zur Verwaltung von Projektpfaden, Vorlagen und Variablenauflösung.
 */

#include <string>
#include <functional>

namespace core {

/**
 * @brief Verwaltet den Projektpfad, Vorlagen und Platzhalter-Ersetzungen.
 *
 * Diese Klasse ist zuständig für das Laden, Wechseln und Initialisieren von Projektverzeichnissen,
 * das Anlegen der Standard-Ordnerstruktur sowie das Auflösen konfigurierter Platzhalter
 * in auszuführenden Systembefehlen.
 */
class ProjectManager {
public:
    /**
     * @brief Callback-Signatur für Log-Nachrichten.
     * @param message Die zu protokollierende Nachricht.
     */
    using LogCallback = std::function<void(const std::string& message)>;

    /**
     * @brief Konstruktor für den ProjectManager.
     * @param log_callback Optionaler Callback zur Weiterleitung von Protokollausgaben.
     */
    explicit ProjectManager(LogCallback log_callback = nullptr);

    /**
     * @brief Lädt den zuletzt genutzten Pfad aus der Konfiguration oder initialisiert das Arbeitsverzeichnis.
     * @return Der ermittelte initiale Projektpfad als std::string.
     */
    std::string initializeDefaultProject();

    /**
     * @brief Setzt ein neues Projektverzeichnis und speichert es in der Konfiguration.
     * @param project_path Der absolute oder relative Pfad zum neuen Projektverzeichnis.
     * @return true bei erfolgreichem Wechsel, andernfalls false.
     */
    bool switchProject(const std::string& project_path);

    /**
     * @brief Initialisiert Standardordner (docs/) und Template-Dateien (requirements.txt, task.txt).
     *
     * Legt nicht existierende Ordner und benötigte Standard-Dateien im aktuellen Projektverzeichnis an.
     */
    void initProjectStructure();

    /**
     * @brief Ersetzt Platzhalter wie {project_path}, {requirements} und {task} in Befehlszeichenketten.
     * @param raw_cmd Der Rohbefehl mit möglichen Platzhaltern.
     * @return Der fertig aufgelöste Befehl mit eingesetzten Pfaden.
     */
    std::string resolveCommandVariables(const std::string& raw_cmd) const;

    /**
     * @brief Gibt den Pfad zu einem konfigurierten Artefakt zurück.
     * @param artKey Der Konfigurationsschlüssel des Artefakts.
     * @param defaultRelPath Der relative Standardpfad, falls in der Konfiguration nichts hinterlegt ist.
     * @return Der absolute oder aufgelöste Pfad zum Artefakt.
     */
    std::string getArtifactPath(const std::string& artKey, const std::string& defaultRelPath) const;

    /**
     * @brief Liefert den aktuellen absoluten Projektpfad.
     * @return Referenz auf den aktuellen Projektpfad-String.
     */
    const std::string& getCurrentProjectPath() const { return m_CurrentProjectPath; }

    /**
     * @brief Liefert den Pfad zur requirements.txt des Projekts.
     * @return Vollständiger Pfad zur requirements.txt.
     */
    std::string getRequirementsPath() const;

    /**
     * @brief Setzt oder aktualisiert den Callback für Log-Ausgaben.
     * @param cb Der aufzurufende Log-Callback.
     */
    void setLogCallback(LogCallback cb) { m_LogCallback = std::move(cb); }

private:
    /**
     * @brief Gibt eine Nachricht über den registrierten Log-Callback aus, falls vorhanden.
     * @param msg Die auszugebende Nachricht.
     */
    void log(const std::string& msg);

    std::string m_CurrentProjectPath; ///< Der aktuell ausgewählte absolute Projektpfad.
    LogCallback m_LogCallback;         ///< Callback zur Weiterleitung von Status- und Fehlermeldungen.
};

} // namespace core