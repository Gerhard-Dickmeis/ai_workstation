/**
 * @file GeminiClient.cpp
 * @brief Implementierung der GeminiClient-Klasse zur Interaktion mit Sprachmodellen über REST/libcurl.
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

#include "GeminiClient.hpp"
#include "core/LogManager.h"
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <libintl.h>
#include <stdexcept>
#include <cstdlib>

#ifndef _
#define _(String) gettext(String)
#endif

using json = nlohmann::json;

namespace {
    /**
     * @brief Callback-Funktion für libcurl zum Sammeln empfangener HTTP-Antwortdaten.
     * @param contents Zeiger auf die empfangenen Datenbytes.
     * @param size Größe eines Datenelements.
     * @param nmemb Anzahl der Datenelemente.
     * @param userp Zeiger auf den Puffer (std::string*).
     * @return Anzahl der verarbeiteten Bytes (size * nmemb).
     */
    size_t WriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
        ((std::string*)userp)->append((char*)contents, size * nmemb);
        return size * nmemb;
    }
}

/**
 * @brief Konstruktor der Klasse GeminiClient.
 * @param modelId Bezeichner des Modells.
 * @param useLlama Flag zur Nutzung von LLaMA/Ollama.
 * @param llamaEndpoint Endpunkt-URL des lokalen Servers.
 * @param timeoutSeconds Timeout in Sekunden.
 */
GeminiClient::GeminiClient(const std::string& modelId, bool useLlama, const std::string& llamaEndpoint, long timeoutSeconds)
    : modelId(modelId), useLlama_(useLlama), llamaEndpoint_(llamaEndpoint), timeoutSeconds_(timeoutSeconds),
      temperature_(0.2) { // Standard-Temperatur auf 0.2 gesetzt
}

/**
 * @brief Getter für die Temperatur.
 * @return Aktuelle Temperatur als double.
 */
double GeminiClient::getTemperature() const {
    return temperature_;
}

/**
 * @brief Setter für die Temperatur.
 * @param temperature Neue Temperatur als double.
 */
void GeminiClient::setTemperature(double temperature) {
    temperature_ = temperature;
}

/**
 * @brief Liest den Google Gemini API-Key aus der Umgebungsvariable aus.
 * @return Der API-Schlüssel als std::string.
 * @throws std::runtime_error Falls GEMINI_API_KEY nicht gesetzt oder leer ist.
 */
std::string GeminiClient::getApiKey() const {
    const char* env = std::getenv("GEMINI_API_KEY");
    if (!env || std::string(env).empty()) {
        core::LogManager::getInstance().logError(_("FEHLER: Kein Google Gemini API-Key gefunden.\n"
            "Bitte setze die Umgebungsvariable in deinem Terminal:\n"
            "  export GEMINI_API_KEY=\"dein_echter_api_key\"\n"));
        throw std::runtime_error(_("GEMINI_API_KEY Umgebungsvariable ist nicht gesetzt."));
    }
    return std::string(env);
}

/**
 * @brief Führt den HTTP-Request mit libcurl aus und wertet die Modellantwort aus.
 */
std::string GeminiClient::executeCurlRequest(const std::string& url, const std::string& jsonStr) const {
    CURL* curl = curl_easy_init();
    if (!curl) {
        throw std::runtime_error(_("CURL Initialisierung fehlgeschlagen."));
    }

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    std::string readBuffer;

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonStr.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &readBuffer);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeoutSeconds_);

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        if (res == CURLE_OPERATION_TIMEDOUT) {
            core::LogManager::getInstance().log(_("\n[!] ZEITÜBERSCHREITUNG (Timeout): Die Anfrage an das LLM hat das konfigurierte Limit von ")
                      + std::to_string(timeoutSeconds_) + _(" Sekunden überschritten!\n"));
        }
        throw std::runtime_error("CURL Fehler: " + std::string(curl_easy_strerror(res)));
    }

    auto responseJson = json::parse(readBuffer);

    if (useLlama_) {
        if (responseJson.contains("choices") && !responseJson["choices"].empty()) {
            auto& choice = responseJson["choices"][0];
            if (choice.contains("message") && choice["message"].contains("content")) {
                std::string reply = choice["message"]["content"].get<std::string>();
                core::LogManager::getInstance().log(_("--- Response ---\n") + reply + _("\n----------------\n"));
                return reply;
            }
        }
    } else {
        if (responseJson.contains("candidates") && !responseJson["candidates"].empty()) {
            auto& candidate = responseJson["candidates"][0];
            if (candidate.contains("content") && candidate["content"].contains("parts") && !candidate["content"]["parts"].empty()) {
                auto& part = candidate["content"]["parts"][0];
                if (part.contains("text")) {
                    std::string reply = part["text"].get<std::string>();
                    core::LogManager::getInstance().log(_("--- Response ---\n") + reply + _("\n----------------\n"));
                    return reply;
                }
            }
        }
    }

    core::LogManager::getInstance().log(_("Return ohne KI Einsprung\n") + readBuffer + "\n");
    return readBuffer;
}

/**
 * @brief Sendet eine einzelne Anfrage an das LLM.
 */
std::string GeminiClient::generateContent(const std::string& prompt, const std::string& systemInstruction) {
    std::vector<ChatMessage> singleTurn = {{"user", prompt}};
    return generateContent(singleTurn, systemInstruction);
}

/**
 * @brief Sendet einen Gesprächsverlauf (Multi-Turn) an das konfigurierte Modell.
 */
std::string GeminiClient::generateContent(const std::vector<ChatMessage>& history, const std::string& systemInstruction) {
    core::LogManager::getInstance().log(_("--- Timeout: ") + std::to_string(timeoutSeconds_)
        + _(" Sekunden (Turns: ") + std::to_string(history.size()) + _(") ---\n"));

    std::string url;
    json payload;

    if (useLlama_) {
        url = llamaEndpoint_ + "/chat/completions";
        json messages = json::array();
        if (!systemInstruction.empty()) {
            messages.push_back({{"role", "system"}, {"content", systemInstruction}});
        }
        for (const auto& msg : history) {
            messages.push_back({{"role", msg.role}, {"content", msg.content}});
        }
        payload = {
            {"model", modelId.empty() ? "llama3" : modelId},
            {"messages", messages},
            {"stream", false},
            {"temperature", temperature_} // Temperatur hier anwenden
        };
    } else {
        std::string apiKey = getApiKey();
        url = "https://generativelanguage.googleapis.com/v1beta/models/" + modelId + ":generateContent?key=" + apiKey;

        if (!systemInstruction.empty()) {
            payload["system_instruction"] = {
                {"parts", {{{"text", systemInstruction}}}}
            };
        }

        json contents = json::array();
        for (const auto& msg : history) {
            // Gemini API erwartet "model" statt "assistant"
            std::string geminiRole = (msg.role == "assistant") ? "model" : "user";
            contents.push_back({
                {"role", geminiRole},
                {"parts", {{{"text", msg.content}}}}
            });
        }
        payload["contents"] = contents;
        payload["generationConfig"] = {
            {"temperature", temperature_} // Temperatur hier anwenden
        };
    }

    return executeCurlRequest(url, payload.dump());
}

