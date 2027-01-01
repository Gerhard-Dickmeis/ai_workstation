/**
 * @file GeminiClient.hpp
 * @brief Header-Datei der GeminiClient-Klasse zur Interaktion mit Sprachmodellen über REST/libcurl.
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

#pragma once

#include <string>
#include <vector>

/**
 * @brief Struktur zur Darstellung einer Chat-Nachricht.
 */
struct ChatMessage {
    std::string role;
    std::string content;
};

/**
 * @brief Klasse zur Interaktion mit Sprachmodellen über REST/libcurl.
 */
class GeminiClient {
public:
    /**
     * @brief Konstruktor der Klasse GeminiClient.
     * @param modelId Bezeichner des Modells.
     * @param useLlama Flag zur Nutzung von LLaMA/Ollama.
     * @param llamaEndpoint Endpunkt-URL des lokalen Servers.
     * @param timeoutSeconds Timeout in Sekunden.
     */
    explicit GeminiClient(const std::string& modelId, bool useLlama = false, const std::string& llamaEndpoint = "", long timeoutSeconds = 30);

    /**
     * @brief Getter für die Temperatur.
     * @return Aktuelle Temperatur als double.
     */
    double getTemperature() const;

    /**
     * @brief Setter für die Temperatur.
     * @param temperature Neue Temperatur als double.
     */
    void setTemperature(double temperature);

    /**
     * @brief Liest den Google Gemini API-Key aus der Umgebungsvariable aus.
     * @return Der API-Schlüssel als std::string.
     * @throws std::runtime_error Falls GEMINI_API_KEY nicht gesetzt oder leer ist.
     */
    std::string getApiKey() const;

    /**
     * @brief Sendet eine einzelne Anfrage an das LLM.
     * @param prompt Die Benutzeranfrage.
     * @param systemInstruction Systeminstruction zur Modellanpassung.
     * @return Antwort des Modells als std::string.
     */
    std::string generateContent(const std::string& prompt, const std::string& systemInstruction = "");

    /**
     * @brief Sendet einen Gesprächsverlauf (Multi-Turn) an das konfigurierte Modell.
     * @param history Der Gesprächsverlauf.
     * @param systemInstruction Systeminstruction zur Modellanpassung.
     * @return Antwort des Modells als std::string.
     */
    std::string generateContent(const std::vector<ChatMessage>& history, const std::string& systemInstruction = "");

private:
    /**
     * @brief Führt den HTTP-Request mit libcurl aus und wertet die Modellantwort aus.
     * @param url Die Ziel-URL für den Request.
     * @param jsonStr Der JSON-String für den Request.
     * @return Antwort des Modells als std::string.
     */
    std::string executeCurlRequest(const std::string& url, const std::string& jsonStr) const;

    std::string modelId;
    bool useLlama_;
    std::string llamaEndpoint_;
    long timeoutSeconds_;

    double temperature_; //!< Temperatur für die Modellantwort
};
