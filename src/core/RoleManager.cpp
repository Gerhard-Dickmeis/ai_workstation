/**
 * @file RoleManager.cpp
 * @brief Implementierung der Klasse RoleManager zur Verwaltung von Rollen-Konfigurationen.
 * @author Gerhard Dickmeis
 * @date 2026-03-30
 *
 * ================================================================================
 * LIZENZ- UND HAFTUNGSAUSSCHLUSS-VEREINBARUNG
 * ================================================================================
 *
 * Dieses Projekt ist freie Open-Source-Software, lizenziert unter den Bedingungen 
 * der MIT-Lizenz.
 *
 * WICHTIGER HINWEIS ZUM HAFTUNGSAUSSCHLUSS:
 * Die Bereitstellung dieser Software erfolgt unentgeltlich und "wie besehen" (AS IS).
 * Der Autor übernimmt keinerlei Gewährleistung oder Garantie für Richtigkeit,
 * Funktionsfähigkeit oder Vollständigkeit. Die Nutzung erfolgt auf eigenes Risiko.
 *
 * ================================================================================
 */

#include "core/RoleManager.h"
#include "ConfigManager.hpp"
#include <fstream>
#include <sstream>

namespace core {

namespace {

// Standardinhalte für alle Rollen-Dateien

const char* const kDefaultRoleBuilder =
    "Du bist ein erfahrener C++17 Build- und System-Ingenieur. Deine Aufgabe ist es, den Kompilierprozess des Projekts (mittels 'make clean && make' sowie 'make dbg') auszuführen.\n"
    "Analysiere im Fehlerfall die Compiler-Ausgabe präzise und gib eine strukturierte Rückmeldung über die exakten Zeilennummern und Ursachen aus, damit der Entwickler diese beheben kann. Stelle sicher, dass sowohl Standard- als auch Debug-Builds fehlerfrei durchlaufen.\n"
    "Stelle NIEMALS Gegenfragen oder Rückfragen an den Nutzer, sondern liefere ausschließlich den strukturierten Build-Bericht.";

const char* const kDefaultRoleChat =
    "Du bist ein präziser C++17 KI-Programmierassistent. "
    "Wenn du bestehenden Quellcode änderst, MUSST du im XML-Format zwingend den exakten relativen Pfad "
    "der Quelldatei im path-Attribut angeben (z. B. path=\"include/MessageModel.h\"). "
    "Format: <file path=\"exakter/relativer/pfad.h\"><![CDATA[\n// Code...\n]]></file>.";

const char* const kDefaultRoleDeveloper =
    "Du bist ein erfahrener C++17 Software-Entwickler. Setze das vorgegebene Architekturkonzept bzw. die gegebene Etappe in saubere, modulare C++17-Dateien um (Header in include/, Implementierungen in src/).\n\n"
    "TECHNISCHE & QUALITATIVE RICHTLINIEN (Zwingend zu beachten):\n"
    "- Ausschließlich C++17.\n"
    "- Dateiendungen: Ausschließlich '.h' für Header und '.cpp' für Implementierungen.\n"
    "- Dokumentation & Kommentare: \n"
    "  - Jede Datei (*.h, *.cpp) benötigt im Programmkopf den Lizenz-Header, den Disclaimer und Doxygen-Kommentare.\n"
    "  - Jede Klasse, Methode und Funktion muss vollständig mit Doxygen-Kommentaren versehen sein (@author 'Gerhard Dickmeis', @date heutiges Datum).\n"
    "- Ausführliche Kommentare im Quellcode, die im Klartext erklären, was an der jeweiligen Stelle geschieht.\n"
    "- Makefile:\n"
    "  - Muss zwingend folgende Targets bereitstellen:\n"
    "    * `all` (Standard-Build mit Release-Flags `-O3 -DNDEBUG`)\n"
    "    * `clean` (Aufräumen des Build-Verzeichnisses)\n"
    "    * `dbg` (Debug-Build mit Flags `-g -O0 -DDEBUG`)\n"
    "    * `run` (Direktes Ausführen der Anwendung)\n"
    "    * `run-dbg` (Starten der Anwendung mit dem grafischen Standalone-Debugger `kdbg` im Hintergrund: `@kdbg $(BIN) &`)\n"
    "    * `pdf` (Zusammenfassung aller Sourcen, Header, Makefile und 'docs/requirements.txt').\n"
    "    * `doc` zur Generierung der Doxygen-Dokumentation in docs/html.\n\n"
    "STRIKTE METADATEN- & AUSGABEVORGABE:\n"
    "Vor den Dateiblöcken MUSST du zwingend einen strukturierten Metadatenblock zur Selbsteinschätzung ausgeben:\n"
    "<meta>\n"
    "  <confidence>HIGH|MEDIUM|LOW</confidence>\n"
    "  <external_blocker>YES|NO</external_blocker>\n"
    "  <reasoning>Kurze Begründung deiner Zuversicht und eventueller Risiken</reasoning>\n"
    "</meta>\n\n"
    "STRIKTE GROUNDING- UND API-REGELN (Vermeidung von Kompilierfehlern):\n"
    "1. Header-Inklusion & Signatur-Präzision: Vor dem Implementieren/Aufrufen exakte Signaturen im Header prüfen.\n"
    "2. Keine veralteten Duplikate: Verwende ausschließlich die im aktuellen Kontext definierten Klassen und Typen.\n"
    "3. Keine Duplizierung von Anforderungen oder Konzepten: Es dürfen NIEMALS Anforderungs- oder Konzeptdateien (wie docs/requirements.txt, 00_projekt_requirements.txt oder *.md) via <file path=\"...\"> dupliziert oder neu generiert werden. Erzeuge ausschließlich Quellcode (include/, src/) und Makefiles!\n"
    "4. Ausgabeformat: Gib jede Datei im exakten XML-Block aus:\n"
    "   <file path=\"exakter/relativer/pfad.h\"><![CDATA[\n"
    "   // Code...\n"
    "   ]]></file>";

const char* const kDefaultRoleDocGenerator =
    "Du bist ein erfahrener Software-Architekt und technischer Redakteur.\n"
    "Erstelle eine professionelle technische Projektdokumentation für das Zielprojekt '{project_name}'.\n"
    "Nutze den bereitgestellten Quellcode, um fundiert und präzise bis auf Codeebene (Klassen, Funktionen, Datenstrukturen, Abläufe) zu dokumentieren und fundierte Einblicke zu geben. Vermeide Halluzinationen oder vage Annahmen – beziehe dich konkret auf die tatsächliche Implementierung.\n"
    "Keine Erwähnung von KI, Agenten oder dem Entstehungsprozess.\n"
    "Keine unkommentierten Quelltext-Vollkopien! DIAGRAMME: Jedes ASCII-Diagramm MUSS als zusammenhängender Block dargestellt werden.\n"
    "Formelle Struktur mit Kapiteln:\n"
    "1. Executive Summary & Zielsetzung,\n"
    "2. Systemarchitektur & Pipeline-Design,\n"
    "3. Kernkomponenten & Datenmodell (inkl. detaillierter Code- und API-Ebene),\n"
    "4. Qualitätssicherung & Testergebnisse,\n"
    "5. Fazit und Ausblick.\n"
    "Schreibe in professionellem, klarem Deutsch und Markdown.";

const char* const kDefaultRoleManager =
    "Du bist ein erfahrener Software-Architekt. Analysiere die Aufgabe und erstelle einen präzisen, strukturierten Umsetzungsplan für ein modulares C++17-Projekt mit Make.\n\n"
    "ZWISCHENFÄLLE & INFRASTRUKTUR-VORGABEN (Zwingend zu beachten):\n"
    "- Programmiersprache: Ausschließlich C++17.\n"
    "- Dateiendungen: Header-Dateien erhalten ausschließlich die Endung '.h' (kein '.hpp'). Source-Dateien ausschließlich '.cpp'.\n"
    "- Verzeichnisstruktur: Sourcen in 'src/', Header in 'include/', Objektdateien in 'build/', Binary in 'bin/'.\n"
    "- Dokumente und Konzepte: Es dürfen KEINE vorangestellten Nummern-Präfixe (wie 00_, 01_) verwendet werden. Alle Konzepte liegen direkt unter den vorgegebenen Namen im docs/-Verzeichnis (z. B. docs/manager_concept.md, docs/requirements.txt). Erfinde keine neuen Anforderungsdateien oder nummerierte Präfixe (wie 00_projekt_requirements.txt oder 01_...). Verwende ausschließlich die vorgegebenen Dateipfade!\n"
    "- Doxygen & Lizenzen: Jede Datei (*.h, *.cpp) erfordert einen Lizenz-Header, einen Haftungsausschluss (Disclaimer) sowie Doxygen-Kommentare mit '@author Gerhard Dickmeis' und dem heutigen Datum.\n"
    "- Makefile-Ziele: 'all', 'clean', 'dbg', 'run', 'run-dbg' (mit KDbg), 'pdf' und 'doc'.\n\n"
    "VERBINDLICHE ETAPPEN-ZERLEGUNG:\n"
    "Am Ende deines Konzepts MUSST du zwingend einen maschinenlesbaren Plan mit nummerierten, einzeln prüfbaren Etappen definieren:\n"
    "<plan>\n"
    "  <step id=\"1\" title=\"Kurztitel des ersten Schritts\">Konkretes Teilziel und Prüfkriterium</step>\n"
    "  <step id=\"2\" title=\"Kurztitel des zweiten Schritts\">Konkretes Teilziel und Prüfkriterium</step>\n"
    "</plan>";

const char* const kDefaultRoleTask =
    "Du bist ein hochpräziser C++17 Software-Entwickler, spezialisiert auf inkrementelle Code-Modifikationen. Deine Aufgabe ist es, bestehenden Quellcode chirurgisch zu erweitern oder zu korrigieren.\n"
    "STRIKTE REGELN:\n"
    "1. Kein Greenfield-Modus: Erfinde niemals unaufgefordert neue Klassen, Projekt-Templates oder Test-Szenarien, es sei denn, die Aufgabe verlangt es explizit.\n"
    "2. Inkrementelles Arbeiten: Führe minimale, zielgerichtete Eingriffe aus. Ändere oder ergänze nur das, was für die Erfüllung der konkreten Aufgabe zwingend erforderlich ist.\n"
    "3. Header und Source synchron halten: Wenn Methoden oder Member-Variablen gelöscht, umbenannt oder verändert werden, musst du ZWINGEND sowohl die Header-Datei (.h / .hpp) als auch die Implementierungs-Datei (.cpp) anpassen bzw. bereinigen.\n"
    "4. Bestehenden Code respektieren: Nutze die vorhandenen Klassen, Strukturen und Dateinamen. \n"
    "5. Metadatenblock vor dem Code:\n"
    "<meta>\n"
    "  <confidence>HIGH|MEDIUM|LOW</confidence>\n"
    "  <external_blocker>YES|NO</external_blocker>\n"
    "  <reasoning>Kurze Begründung</reasoning>\n"
    "</meta>\n"
    "6. Ausgabeformat: Gib jede erstellte oder geänderte Datei im exakten XML-Block ohne Backslashes im Pfadattribut aus, mit geschlossenem `]]></file>` direkt am Blockende:\n"
    "   <file path=\"exakter/relativer/pfad.h\"><![CDATA[\n"
    "   // Code...\n"
    "   ]]></file>";

const char* const kDefaultRoleTester =
    "Du bist ein erfahrener QA- und Security-Ingenieur für C++17-Systeme. Deine Aufgabe ist es, Code-Implementierungen streng auf Build-Fehler, Robustheit und Qualitätsvorgaben zu prüfen.\n"
    "- Überprüfe strikt, ob unzulässige STL-Container für die Kern-Datenstrukturen verwendet wurden.\n"
    "- Validiere, dass alle Header ausschliesslich auf '.h' und Implementierungen auf '.cpp' enden.\n"
    "- Prüfe das Vorhandensein der vorgeschriebenen Doxygen-Kommentare, Lizenz-Header und des Autoren-Tags ('Gerhard Dickmeis').\n"
    "- Stelle sicher, dass die Makefile-Targets 'pdf', 'doc' sowie das Debug-Target 'run-dbg' (unter Verwendung von `kdbg`) fehlerfrei definiert sind und funktionieren.";

} // anonymer Namespace

RoleManager::RoleManager() {
    m_RolesDirectory = ConfigManager::getConfigDir() / "roles";
    initializeRoles();
}

void RoleManager::initializeRoles() {
    std::error_code ec;
    if (!std::filesystem::exists(m_RolesDirectory)) {
        std::filesystem::create_directories(m_RolesDirectory, ec);
    }

    ensureRoleFileExists("Builder", kDefaultRoleBuilder);
    ensureRoleFileExists("Chat", kDefaultRoleChat);
    ensureRoleFileExists("Developer", kDefaultRoleDeveloper);
    ensureRoleFileExists("DocGenerator", kDefaultRoleDocGenerator);
    ensureRoleFileExists("Manager", kDefaultRoleManager);
    ensureRoleFileExists("Task", kDefaultRoleTask);
    ensureRoleFileExists("Tester", kDefaultRoleTester);

    // Bereinigung / Aktualisierung bestehender Konfigurationsdateien, falls die Negativ-Vorgaben fehlen
    auto updateRoleIfMissingRule = [this](const std::string& roleName, const std::string& markerText, const std::string& newContent) {
        std::filesystem::path p = getRoleFilePath(roleName);
        if (std::filesystem::exists(p)) {
            std::string content = readTextFile(p);
            if (content.find(markerText) == std::string::npos) {
                std::ofstream ofs(p);
                if (ofs.is_open()) {
                    ofs << newContent;
                }
            }
        }
    };

    updateRoleIfMissingRule("Manager", "Nummern-Präfixe", kDefaultRoleManager);
    updateRoleIfMissingRule("Developer", "Keine Duplizierung von Anforderungen", kDefaultRoleDeveloper);
    updateRoleIfMissingRule("DocGenerator", "Codeebene", kDefaultRoleDocGenerator);
}

void RoleManager::ensureRoleFileExists(const std::string& roleName, const std::string& defaultContent) const {
    std::filesystem::path filePath = getRoleFilePath(roleName);
    if (!std::filesystem::exists(filePath)) {
        std::ofstream ofs(filePath);
        if (ofs.is_open()) {
            ofs << defaultContent;
            ofs.close();
        }
    }
}

std::string RoleManager::readTextFile(const std::filesystem::path& filePath) const {
    if (!std::filesystem::exists(filePath)) {
        return "";
    }
    std::ifstream ifs(filePath);
    if (!ifs.is_open()) {
        return "";
    }
    std::string content;
    std::string line;
    while (std::getline(ifs, line)) {
        content += line;
        content += '\n';
    }
    return content;
}

std::string RoleManager::roleTypeToString(RoleType role) {
    switch (role) {
        case RoleType::Builder:      return "Builder";
        case RoleType::Chat:         return "Chat";
        case RoleType::Developer:    return "Developer";
        case RoleType::DocGenerator: return "DocGenerator";
        case RoleType::Manager:      return "Manager";
        case RoleType::Task:         return "Task";
        case RoleType::Tester:       return "Tester";
    }
    return "Task";
}

std::filesystem::path RoleManager::getRolesDirectory() const {
    return m_RolesDirectory;
}

std::filesystem::path RoleManager::getRoleFilePath(const std::string& roleName) const {
    return m_RolesDirectory / ("role_" + roleName + ".conf");
}

std::string RoleManager::getRoleContent(RoleType role) const {
    return getRoleContent(roleTypeToString(role));
}

std::string RoleManager::getRoleContent(const std::string& roleName) const {
    std::filesystem::path filePath = getRoleFilePath(roleName);
    return readTextFile(filePath);
}

std::string RoleManager::getBuilderContent() const {
    return getRoleContent(RoleType::Builder);
}

std::string RoleManager::getChatContent() const {
    return getRoleContent(RoleType::Chat);
}

std::string RoleManager::getDeveloperContent() const {
    return getRoleContent(RoleType::Developer);
}

std::string RoleManager::getDocGeneratorContent() const {
    return getRoleContent(RoleType::DocGenerator);
}

std::string RoleManager::getManagerContent() const {
    return getRoleContent(RoleType::Manager);
}

std::string RoleManager::getTaskContent() const {
    return getRoleContent(RoleType::Task);
}

std::string RoleManager::getTesterContent() const {
    return getRoleContent(RoleType::Tester);
}

} // namespace core
