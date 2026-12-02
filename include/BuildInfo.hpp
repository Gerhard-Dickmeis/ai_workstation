#ifndef BUILD_INFO_HPP
#define BUILD_INFO_HPP

#include <string>

/**
 * @file BuildInfo.hpp
 * @brief Deklaration der Klasse BuildInfo zur Bereitstellung von Build- und Versionsmetadaten.
 * @author Gerhard
 */

/**
 * @class BuildInfo
 * @brief Statische Hilfsklasse zur Abfrage von Build-Konfiguration, Git-Informationen und Compiler-Version.
 */
class BuildInfo {
public:
    BuildInfo() = delete;

    /**
     * @brief Liefert den Namen der Anwendung.
     * @return Anwendungsname als String.
     */
    [[nodiscard]] static std::string getAppName();

    /**
     * @brief Liefert die Versionsnummer der Anwendung.
     * @return Versionsnummer als String.
     */
    [[nodiscard]] static std::string getVersion();

    /**
     * @brief Liefert den Build-Typ (z. B. "Debug" oder "Release").
     * @return Build-Typ als String.
     */
    [[nodiscard]] static std::string getBuildType();

    /**
     * @brief Liefert den Git-Commit-Hash des aktuellen Builds.
     * @return Git-Hash als String.
     */
    [[nodiscard]] static std::string getGitCommit();

    /**
     * @brief Liefert den Git-Branch-Namen.
     * @return Branch-Name als String.
     */
    [[nodiscard]] static std::string getGitBranch();

    /**
     * @brief Liefert den Kompilierungszeitstempel.
     * @return Datum und Uhrzeit des Builds als String.
     */
    [[nodiscard]] static std::string getBuildTimestamp();

    /**
     * @brief Liefert Informationen über den verwendeten Compiler.
     * @return Compiler-Identifikator und Versionsnummer.
     */
    [[nodiscard]] static std::string getCompiler();

    /**
     * @brief Prüft, ob es sich um einen Debug-Build handelt.
     * @return true bei aktivem DEBUG-Makro, sonst false.
     */
    [[nodiscard]] static bool isDebugBuild();

    /**
     * @brief Liefert eine formatierte Zusammenfassung aller Build-Informationen für Dialoge.
     * @return Formatierter mehrzeiliger String.
     */
    [[nodiscard]] static std::string getSummary();
};

#endif // BUILD_INFO_HPP