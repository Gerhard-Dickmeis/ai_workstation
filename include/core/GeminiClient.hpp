/**
 * @file GeminiClient.hpp
 * @brief Deklaration der Klasse GeminiClient und Datenstrukturen für API-Anfragen an Google Gemini oder lokale LLMs.
 * @author Gerhard Dickmeis
 * @date 2026-11-12
 */

#ifndef GEMINI_CLIENT_HPP
#define GEMINI_CLIENT_HPP

#include <string>
#include <vector>

/**
 * @struct ChatMessage
 * @brief Repräsentiert eine einzelne Nachricht im Gesprächsverlauf (User oder Assistant).
 */
struct ChatMessage {
    std::string role;    ///< Rolle des Absenders ("user" oder "assistant")
    std::string content; ///< Reiner Nachrichteninhalt
};

/**
 * @class GeminiClient
 * @brief Kapselt die Kommunikation mit der Google Gemini API oder einem lokalen LLAMA/Ollama-Endpoint via libcurl.
 */
class GeminiClient {
public:
    /**
     * @brief Konstruktor für den GeminiClient.
     * @param modelId Bezeichner des zu verwendenden Sprachmodells (z. B. "gemini-3.8-flash" oder "llama3").
     * @param useLlama Gibt an, ob ein lokaler LLAMA/Ollama-Endpoint anstelle der Gemini API verwendet werden soll.
     * @param llamaEndpoint Basis-URL des lokalen LLM-Servers (Default: "http://localhost:11434/v1").
     * @param timeoutSeconds Maximales Timeout für Netzwerkanfragen in Sekunden (Default: 180).
     */
    explicit GeminiClient(const std::string& modelId, bool useLlama = false,
                          const std::string& llamaEndpoint = "http://localhost:11434/v1",
                          long timeoutSeconds = 180L);

    /**
     * @brief Sendet einen einzelnen Prompt an das konfigurierte Modell und gibt die Antwort zurück.
     * @param prompt Die eigentliche Benutzeranfrage bzw. Aufgabenstellung.
     * @param systemInstruction Optionale Systemanweisung zur Verhaltenssteuerung des Modells.
     * @return Die vom Sprachmodell generierte Antwort als std::string.
     * @throws std::runtime_error Wenn die Initialisierung fehlschlägt, die Netzwerkanfrage scheitert oder der API-Key fehlt.
     */
    std::string generateContent(const std::string& prompt, const std::string& systemInstruction = "");

    /**
     * @brief Sendet einen kompletten Gesprächsverlauf (Multi-Turn History) an das Modell.
     * @param history Chronologische Liste von ChatMessage-Einträgen (letzter Eintrag muss "user" sein).
     * @param systemInstruction Optionale Systemanweisung zur Verhaltenssteuerung des Modells.
     * @return Die vom Sprachmodell generierte Antwort als std::string.
     * @throws std::runtime_error Bei Initialisierungs-, Übertragungs- oder API-Fehlern.
     */
    std::string generateContent(const std::vector<ChatMessage>& history, const std::string& systemInstruction = "");

private:
    std::string modelId;        ///< Bezeichner des Zielmodells.
    bool useLlama_;             ///< Steuert, ob LLAMA/Ollama statt der Gemini API genutzt wird.
    std::string llamaEndpoint_; ///< Endpunkt-URL für lokale LLAMA/Ollama-Instanzen.
    long timeoutSeconds_;       ///< Timeout für libcurl-Anfragen in Sekunden.

    /**
     * @brief Ermittelt den Gemini-API-Key aus der Umgebungsvariable GEMINI_API_KEY.
     * @return Der ausgelesene API-Key.
     * @throws std::runtime_error Wenn die Umgebungsvariable nicht gesetzt oder leer ist.
     */
    std::string getApiKey() const;

    /**
     * @brief Führt den eigentlichen HTTP-POST-Request via libcurl aus und parst die JSON-Antwort.
     * @param url Ziel-URL des API-Endpunkts.
     * @param jsonStr Serialisierte JSON-Payload.
     * @return Extrahierter Antworttext des Modells.
     */
    std::string executeCurlRequest(const std::string& url, const std::string& jsonStr) const;
};

#endif // GEMINI_CLIENT_HPP