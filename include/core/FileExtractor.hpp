/**
 * @file FileExtractor.hpp
 * @brief Deklaration der Klasse FileExtractor zur robusten Extraktion von Quellcode-Dateien,
 *        Etappen-Plänen und Ausführungs-Metadaten aus KI-Antworten.
 * @author Gerhard Dickmeis
 * @date 2026-11-15
 */

#pragma once

#include <string>
#include <vector>

/**
 * @struct ExtractedFile
 * @brief Repräsentiert eine aus der KI-Antwort isolierte Datei mit relativem Pfad und Inhalt.
 */
struct ExtractedFile {
    std::string path;    ///< Relativer Zielpfad der Datei (z. B. "src/gui/ChatView.cpp")
    std::string content; ///< Extrahierter, bereinigter Quellcode-Inhalt
};

/**
 * @struct TaskStep
 * @brief Repräsentiert einen Teilschritt innerhalb eines Etappen-Plans des Managers.
 */
struct TaskStep {
    int id = 0;                  ///< Schrittnummer (1-basiert)
    std::string title;           ///< Kurztitel der Etappe
    std::string description;     ///< Detailliertes Ziel & Prüfkriterium
};

/**
 * @struct ExecutionMetadata
 * @brief Selbsteinschätzung und Diagnose des Developers zur Code-Generierung.
 */
struct ExecutionMetadata {
    std::string confidence = "HIGH";  ///< Zuversicht: HIGH, MEDIUM oder LOW
    bool externalBlocker = false;     ///< True, wenn ein externer Blocker vermutet wird
    std::string reasoning;            ///< Kurze Begründung / Erläuterung
};

/**
 * @class FileExtractor
 * @brief Isoliert Dateiblöcke, Etappenpläne und Metadaten aus KI-Textantworten.
 */
class FileExtractor {
public:
    /**
     * @brief Konstruktor mit konfigurierbaren Markern.
     * @param startTagPrefix Präfix des Start-Tags (Standard: "<file")
     * @param endTag Vollständiges End-Tag (Standard: "</file>")
     * @param cdataStart Optionaler innerer CDATA-Startmarker (Standard: "<![CDATA[")
     * @param cdataEnd Optionaler innerer CDATA-Endmarker (Standard: "]]>")
     */
    explicit FileExtractor(std::string startTagPrefix = "<file",
                           std::string endTag = "</file>",
                           std::string cdataStart = "<![CDATA[",
                           std::string cdataEnd = "]]>");

    /**
     * @brief Setzt Start- und End-Tag neu.
     * @param startTagPrefix Präfix des Start-Tags (z. B. "<file").
     * @param endTag Vollständiges End-Tag (z. B. "</file>").
     */
    void setTags(const std::string& startTagPrefix, const std::string& endTag);

    /**
     * @brief Setzt optionale innere CDATA-Marker neu.
     * @param cdataStart Startmarker (z. B. "<![CDATA[").
     * @param cdataEnd Endmarker (z. B. "]]>").
     */
    void setCdataMarkers(const std::string& cdataStart, const std::string& cdataEnd);

    /**
     * @brief Extrahiert alle Quellcodedateien aus der Antwort.
     * @param response Rohtext-Antwort des Sprachmodells.
     * @return Vektor aller gefundenen und bereinigten ExtractedFile-Objekte.
     */
    [[nodiscard]] std::vector<ExtractedFile> extract(const std::string& response) const;

    /**
     * @brief Parst einen strukturierten Plan (<plan><step id=".." title="..">...</step></plan>) aus dem Text.
     * @param response Rohtext-Antwort des Managers.
     * @return Vektor mit TaskStep-Einträgen.
     */
    [[nodiscard]] static std::vector<TaskStep> extractPlan(const std::string& response);

    /**
     * @brief Parst den Metadatenblock (<meta>...</meta>) aus der Entwickler-Antwort.
     * @param response Rohtext-Antwort des Entwicklers.
     * @return Extrahierte ExecutionMetadata Struktur.
     */
    [[nodiscard]] static ExecutionMetadata extractMetadata(const std::string& response);

private:
    std::string startTagPrefix_;
    std::string endTag_;
    std::string cdataStart_;
    std::string cdataEnd_;

    /**
     * @brief Hilfsfunktion zum Entfernen führender und nachfolgender Leerzeichen und Zeilenumbrüche.
     * @param str Der zu bereinigende Eingabestring.
     * @return Bereinigter String ohne führende und nachfolgende Leerraumzeichen.
     */
    static std::string trimHorizontal(const std::string& str);

    /**
     * @brief Extrahiert den Pfadwert des 'path'-Attributs aus einer Start-Tag-Zeile.
     * @param tagLine Textzeile, die das Start-Tag enthält.
     * @return Extrahierter Pfadstring oder leerer String, falls kein Pfadattribut vorliegt.
     */
    static std::string parsePathAttribute(const std::string& tagLine);
};