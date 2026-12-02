/**
 * @file OrchestratorLock.cpp
 * @brief Implementierung der RAII OrchestratorLock-Klasse.
 * @author Gerhard
 */
#include "core/OrchestratorLock.hpp"
#include "ConfigManager.hpp"
#include <fstream>
#include <system_error>

// Statischer Zeiger für globale Signalabfänge
OrchestratorLock* OrchestratorLock::globalLock = nullptr;

/**
 * @brief Erstellt die Sperrdatei ~/.config/ai_workstation/orchestrator.lock.
 */
OrchestratorLock::OrchestratorLock() {
    auto dir = ConfigManager::getConfigDir(); // Liefert ~/.config/ai_workstation
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    lockFilePath_ = dir / "orchestrator.lock";
    
    std::ofstream ofs(lockFilePath_);
    if (ofs.is_open()) {
        ofs << "RUNNING" << std::endl;
        active_ = true;
    }
}

/**
 * @brief Destruktor für OrchestratorLock.
 */
OrchestratorLock::~OrchestratorLock() {
    release();
}

/**
 * @brief Entfernt die Lock-Datei physisch von der Festplatte.
 */
void OrchestratorLock::release() {
    if (active_) {
        std::error_code ec;
        std::filesystem::remove(lockFilePath_, ec);
        active_ = false;
        if (globalLock == this) {
            globalLock = nullptr;
        }
    }
}

/**
 * @brief Prüft, ob der Lock noch aktiv bzw. die Datei existent ist.
 */
bool OrchestratorLock::isRunning() {
    auto lockPath = ConfigManager::getConfigDir() / "orchestrator.lock";
    return std::filesystem::exists(lockPath);
}