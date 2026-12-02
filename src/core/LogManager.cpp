/**
 * @file LogManager.cpp
 * @brief Implementierung des LogManagers und der LogStreamBuf-Pufferumleitung.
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

#include "core/LogManager.h"

namespace core {

// ================================================================================
// LogStreamBuf Implementierung
// ================================================================================

LogStreamBuf::LogStreamBuf(std::streambuf* originalBuf, OutputCallback callback)
    : m_originalBuf(originalBuf), m_callback(std::move(callback)) {
}

LogStreamBuf::~LogStreamBuf() {
    sync();
}

LogStreamBuf::int_type LogStreamBuf::overflow(int_type ch) {
    if (ch == traits_type::eof()) {
        return traits_type::not_eof(ch);
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    thread_local bool inRecursion = false;
    if (inRecursion) {
        if (m_originalBuf) {
            return m_originalBuf->sputc(static_cast<char>(ch));
        }
        return ch;
    }

    char c = static_cast<char>(ch);
    if (m_originalBuf) {
        m_originalBuf->sputc(c);
    }

    m_buffer += c;
    if (c == '\n' || m_buffer.size() >= 1024) {
        if (m_callback) {
            inRecursion = true;
            m_callback(m_buffer);
            inRecursion = false;
        }
        m_buffer.clear();
    }
    return ch;
}

std::streamsize LogStreamBuf::xsputn(const char_type* s, std::streamsize count) {
    if (count <= 0) {
        return 0;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    thread_local bool inRecursion = false;
    if (inRecursion) {
        if (m_originalBuf) {
            return m_originalBuf->sputn(s, count);
        }
        return count;
    }

    // Zuerst weiterhin auf die Originalkonsole ausgeben
    if (m_originalBuf) {
        m_originalBuf->sputn(s, count);
    }

    m_buffer.append(s, static_cast<size_t>(count));

    // Falls ein Zeilenumbruch enthalten ist, senden wir den Block bis zum Zeilenumbruch direkt ab
    size_t lastNl = m_buffer.rfind('\n');
    if (lastNl != std::string::npos) {
        std::string toSend = m_buffer.substr(0, lastNl + 1);
        m_buffer.erase(0, lastNl + 1);
        if (m_callback) {
            inRecursion = true;
            m_callback(toSend);
            inRecursion = false;
        }
    } else if (m_buffer.size() >= 512) {
        if (m_callback) {
            inRecursion = true;
            m_callback(m_buffer);
            inRecursion = false;
        }
        m_buffer.clear();
    }

    return count;
}

int LogStreamBuf::sync() {
    std::lock_guard<std::mutex> lock(m_mutex);
    thread_local bool inRecursion = false;
    if (!inRecursion && !m_buffer.empty()) {
        if (m_callback) {
            inRecursion = true;
            m_callback(m_buffer);
            inRecursion = false;
        }
        m_buffer.clear();
    }
    if (m_originalBuf) {
        m_originalBuf->pubsync();
    }
    return 0;
}

// ================================================================================
// LogManager Implementierung
// ================================================================================

LogManager::LogManager() = default;

LogManager::~LogManager() {
    disableStreamRedirection();
}

LogManager& LogManager::getInstance() {
    static LogManager instance;
    return instance;
}

void LogManager::setLogCallback(LogCallback callback) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_logCallback = std::move(callback);
}

void LogManager::clearLogCallback() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_logCallback = nullptr;
}

void LogManager::dispatch(const std::string& message) {
    LogCallback cb;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        cb = m_logCallback;
    }
    if (cb) {
        cb(message);
    } else {
        // Fallback: Falls kein GUI-Callback registriert ist (z. B. CLI-Betrieb),
        // Nachricht direkt auf der Standardkonsole ausgeben.
        std::cout << message;
        std::cout.flush();
    }
}

void LogManager::log(const std::string& message) {
    if (message.empty()) return;
    dispatch(message);
}

void LogManager::logInfo(const std::string& message) {
    std::string line = "[*] " + message;
    if (line.back() != '\n') line += '\n';
    log(line);
}

void LogManager::logWarning(const std::string& message) {
    std::string line = "[?] " + message;
    if (line.back() != '\n') line += '\n';
    log(line);
}

void LogManager::logError(const std::string& message) {
    std::string line = "[!] " + message;
    if (line.back() != '\n') line += '\n';
    log(line);
}

void LogManager::enableStreamRedirection() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_redirectionEnabled) {
        return;
    }

    m_origCoutBuf = std::cout.rdbuf();
    m_origCerrBuf = std::cerr.rdbuf();

    m_coutStreamBuf = std::make_unique<LogStreamBuf>(m_origCoutBuf, [this](const std::string& msg) {
        dispatch(msg);
    });
    m_cerrStreamBuf = std::make_unique<LogStreamBuf>(m_origCerrBuf, [this](const std::string& msg) {
        dispatch(msg);
    });

    std::cout.rdbuf(m_coutStreamBuf.get());
    std::cerr.rdbuf(m_cerrStreamBuf.get());

    m_redirectionEnabled = true;
}

void LogManager::disableStreamRedirection() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_redirectionEnabled) {
        return;
    }

    // Zuerst die Streams zurücksetzen
    if (m_origCoutBuf) {
        std::cout.rdbuf(m_origCoutBuf);
        m_origCoutBuf = nullptr;
    }
    if (m_origCerrBuf) {
        std::cerr.rdbuf(m_origCerrBuf);
        m_origCerrBuf = nullptr;
    }

    // Danach die umleitenden Puffer aufräumen
    m_coutStreamBuf.reset();
    m_cerrStreamBuf.reset();

    m_redirectionEnabled = false;
}

bool LogManager::isStreamRedirectionEnabled() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_redirectionEnabled;
}

} // namespace core