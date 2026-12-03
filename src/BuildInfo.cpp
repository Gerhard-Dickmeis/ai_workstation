/**
 * @file BuildInfo.cpp
 * @brief Implementierung der statischen Metadaten-Abfragemethoden der BuildInfo-Klasse.
 * @author Gerhard
 */

#include "BuildInfo.hpp"
#include <sstream>

// Standard-Fallbacks falls Präprozessor-Makros nicht vom Makefile gesetzt wurden
#ifndef APP_NAME
#define APP_NAME "ai_workstation"
#endif

#ifndef APP_VERSION
#define APP_VERSION " 1.1.2"
#endif

#ifndef BUILD_TYPE
#define BUILD_TYPE "Release"
#endif

#ifndef APP_GIT_COMMIT
#define APP_GIT_COMMIT "unknown"
#endif

#ifndef APP_GIT_BRANCH
#define APP_GIT_BRANCH "unknown"
#endif

#ifndef APP_BUILD_TIMESTAMP
#define APP_BUILD_TIMESTAMP __DATE__ " " __TIME__
#endif

#ifndef __VERSION__
#define COMPILER_INFO "GCC/Clang (unknown version)"
#else
#define COMPILER_INFO __VERSION__
#endif

/**
 * @brief Gibt den definierten Anwendungsnamen zurück.
 * @return Anwendungsname als String.
 */
std::string BuildInfo::getAppName() {
    return APP_NAME;
}

/**
 * @brief Gibt die Versionsnummer zurück.
 * @return Version als String.
 */
std::string BuildInfo::getVersion() {
    return APP_VERSION;
}

/**
 * @brief Gibt den Build-Typ zurück.
 * @return Build-Typ ("Debug" oder "Release").
 */
std::string BuildInfo::getBuildType() {
    return BUILD_TYPE;
}

/**
 * @brief Gibt den Git-Commit-Hash zurück.
 * @return Commit-Hash.
 */
std::string BuildInfo::getGitCommit() {
    return APP_GIT_COMMIT;
}

/**
 * @brief Gibt den Git-Branch-Namen zurück.
 * @return Branch-Name.
 */
std::string BuildInfo::getGitBranch() {
    return APP_GIT_BRANCH;
}

/**
 * @brief Gibt das Erstellungsdatum und die Uhrzeit des Kompiliervorgangs zurück.
 * @return Formatierter Zeitstempel.
 */
std::string BuildInfo::getBuildTimestamp() {
    return APP_BUILD_TIMESTAMP;
}

/**
 * @brief Gibt die Versionsinformationen des Compilers zurück.
 * @return Compiler-String.
 */
std::string BuildInfo::getCompiler() {
    return COMPILER_INFO;
}

/**
 * @brief Überprüft, ob das Programm im Debug-Modus kompiliert wurde.
 * @return true bei Debug-Build, sonst false.
 */
bool BuildInfo::isDebugBuild() {
#ifdef DEBUG
    return true;
#else
    return false;
#endif
}

/**
 * @brief Erstellt eine formatierte Übersicht der Build-Informationen für Hilfe- und About-Dialoge.
 * @return Mehrzeiliger Info-String.
 */
std::string BuildInfo::getSummary() {
    std::ostringstream oss;
    oss << getAppName() << " v" << getVersion() << " (" << getBuildType() << ")\n"
        << "Build:     " << getBuildTimestamp() << "\n"
        << "Branch:    " << getGitBranch() << "\n"
        << "Commit:    " << getGitCommit() << "\n"
        << "Compiler:  " << getCompiler();
    return oss.str();
}
