/**
 * @file OrchestratorLock.hpp
 * @brief Deklaration der OrchestratorLock-Klasse zur Signalisierung eines aktiven Orchestrator-Laufs.
 * @author Gerhard
 */
#pragma once

#include <filesystem>

/**
 * @class OrchestratorLock
 * @brief RAII Lock-Klasse zur Signalisierung eines aktiven Orchestrator-Laufs via Lockfile.
 * 
 * Verhindert parallele Ausführungen mehrerer Orchestrator-Instanzen und räumt
 * die Lock-Datei beim Zerstören des Objekts oder bei Signalunterbrechungen automatisch auf.
 */
class OrchestratorLock {
public:
    /**
     * @brief Konstruktor für das OrchestratorLock.
     * Erstellt die Sperrdatei im Konfigurationsverzeichnis.
     */
    OrchestratorLock();

    /**
     * @brief Destruktor.
     * Gibt das Lock automatisch frei und entfernt die Lockdatei.
     */
    ~OrchestratorLock();

    /**
     * @brief Manuelles Freigeben und Entfernen der Sperrdatei.
     */
    void release();
    
    /**
     * @brief Zentraler Status-Check, ob ein Orchestrator-Lock aktiv ist.
     */
    static bool isRunning();

    OrchestratorLock(const OrchestratorLock&) = delete;
    OrchestratorLock& operator=(const OrchestratorLock&) = delete;

    /// Zeiger auf das global aktive Lock, damit Signal-Handler darauf zugreifen können
    static OrchestratorLock* globalLock;

private:
    std::filesystem::path lockFilePath_; ///< Absoluter Pfad zur Lock-Datei
    bool active_ = false;                ///< Status, ob die Sperre aktiv gehalten wird
};