/**
 * @file ClangNavigator.cpp
 * @brief Implementierung der Klasse ClangNavigator für semantische C++-Symbolsuche,
 *        asynchrones Multithreaded Hintergrund-Indexing und AST-Traversierung mit libclang.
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

#include "gui/ClangNavigator.hpp"
#include "core/LogManager.h"
#include "core/I18n.h"
#include <glibmm/main.h>
#include <nlohmann/json.hpp>
#include <iostream>
#include <fstream>
#include <algorithm>
#include <filesystem>
#include <vector>
#include <sstream>
#include <cstdio>
#include <chrono>
#include <mutex>

namespace {

/**
 * @brief Ermittelt die optimale Thread-Anzahl für die parallele Index-Suche und -Erstellung.
 * Verwendet bei Multiprozessor-Rechnern exakt 50% der Hardware-Cores.
 * @return Anzahl Threads (mindestens 1).
 */
unsigned int get_optimal_thread_count() {
    unsigned int hardware_cores = std::thread::hardware_concurrency();
    if (hardware_cores <= 1) {
        return 1;
    }
    return std::max(1u, hardware_cores / 2);
}

/**
 * @brief Liest den Änderungszeitpunkt einer Datei in Sekunden seit der Epoche aus.
 * @param file_path Dateipfad.
 * @return Zeitstempel in Sekunden oder 0 bei Fehlern.
 */
int64_t get_file_modification_time(const std::string& file_path) {
    std::error_code ec;
    auto ftime = std::filesystem::last_write_time(file_path, ec);
    if (ec) return 0;
    auto sctp = std::chrono::time_point_cast<std::chrono::seconds>(
        ftime - decltype(ftime)::clock::now() + std::chrono::system_clock::now()
    );
    return sctp.time_since_epoch().count();
}

/**
 * @brief Bereinigt einen String auf gültiges UTF-8 und ersetzt ungültige Bytefolgen
 *        durch das Unicode Replacement Character (U+FFFD).
 * @param input Eingabestring mit potenziell ungültigen Bytes.
 * @return Gültiger UTF-8-String.
 */
std::string sanitize_utf8(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    const auto* bytes = reinterpret_cast<const unsigned char*>(input.data());
    size_t i = 0;
    const size_t n = input.size();

    while (i < n) {
        unsigned char c = bytes[i];
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
            ++i;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < n &&
                   (bytes[i + 1] & 0xC0) == 0x80 &&
                   (c >= 0xC2)) {
            out.append(input, i, 2);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < n &&
                   (bytes[i + 1] & 0xC0) == 0x80 &&
                   (bytes[i + 2] & 0xC0) == 0x80 &&
                   !(c == 0xE0 && bytes[i + 1] < 0xA0) &&
                   !(c == 0xED && bytes[i + 1] >= 0xA0)) {
            out.append(input, i, 3);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < n &&
                   (bytes[i + 1] & 0xC0) == 0x80 &&
                   (bytes[i + 2] & 0xC0) == 0x80 &&
                   (bytes[i + 3] & 0xC0) == 0x80 &&
                   !(c == 0xF0 && bytes[i + 1] < 0x90) &&
                   !(c == 0xF4 && bytes[i + 1] > 0x8F)) {
            out.append(input, i, 4);
            i += 4;
        } else {
            out.append("\xEF\xBF\xBD");
            ++i;
        }
    }
    return out;
}

} // anonymer Namespace

// ================================================================================
// SymbolReferenceStore Implementierung
// ================================================================================

void SymbolReferenceStore::add_reference(const std::string& usr, const ReferenceItem& item) {
    if (usr.empty()) return;
    std::unique_lock<std::shared_mutex> lock(m_index_mutex);
    m_usr_references[usr].push_back(item);
    m_file_to_usrs[item.file_path].insert(usr);
}

void SymbolReferenceStore::add_references_for_file(const std::string& file_path, const std::vector<std::pair<std::string, ReferenceItem>>& items) {
    if (items.empty()) return;
    std::unique_lock<std::shared_mutex> lock(m_index_mutex);
    auto& usr_set = m_file_to_usrs[file_path];
    for (const auto& [usr, item] : items) {
        if (!usr.empty()) {
            m_usr_references[usr].push_back(item);
            usr_set.insert(usr);
        }
    }
}

void SymbolReferenceStore::clear_file(const std::string& file_path) {
    std::unique_lock<std::shared_mutex> lock(m_index_mutex);
    auto it = m_file_to_usrs.find(file_path);
    if (it == m_file_to_usrs.end()) {
        return;
    }

    for (const auto& usr : it->second) {
        auto ref_it = m_usr_references.find(usr);
        if (ref_it != m_usr_references.end()) {
            auto& refs = ref_it->second;
            refs.erase(
                std::remove_if(refs.begin(), refs.end(), [&file_path](const ReferenceItem& r) {
                    return r.file_path == file_path;
                }),
                refs.end()
            );

            if (refs.empty()) {
                m_usr_references.erase(ref_it);
            }
        }
    }

    m_file_to_usrs.erase(it);
}

std::vector<ReferenceItem> SymbolReferenceStore::get_references(const std::string& usr) const {
    if (usr.empty()) return {};
    std::shared_lock<std::shared_mutex> lock(m_index_mutex);
    auto it = m_usr_references.find(usr);
    if (it != m_usr_references.end()) {
        return it->second;
    }
    return {};
}

/**
 * @brief Durchsucht den Index multithreaded nach Symbolnamen (unter Verwendung von 50% der Cores).
 */
std::vector<ReferenceItem> SymbolReferenceStore::find_references_by_name(const std::string& symbol_name) const {
    if (symbol_name.empty()) return {};

    std::shared_lock<std::shared_mutex> lock(m_index_mutex);
    if (m_usr_references.empty()) return {};

    unsigned int num_threads = get_optimal_thread_count();

    if (num_threads <= 1 || m_usr_references.size() < 64) {
        std::vector<ReferenceItem> matched;
        for (const auto& [_, refs] : m_usr_references) {
            for (const auto& item : refs) {
                if (item.symbol_name == symbol_name) {
                    matched.push_back(item);
                }
            }
        }
        return matched;
    }

    std::vector<const std::vector<ReferenceItem>*> ref_lists;
    ref_lists.reserve(m_usr_references.size());
    for (const auto& [_, refs] : m_usr_references) {
        ref_lists.push_back(&refs);
    }

    size_t total_lists = ref_lists.size();
    num_threads = std::min(num_threads, static_cast<unsigned int>(total_lists));

    std::vector<std::vector<ReferenceItem>> thread_results(num_threads);
    std::vector<std::thread> workers;
    workers.reserve(num_threads);

    size_t chunk_size = (total_lists + num_threads - 1) / num_threads;

    for (unsigned int t = 0; t < num_threads; ++t) {
        size_t start = t * chunk_size;
        size_t end = std::min(start + chunk_size, total_lists);

        workers.emplace_back([&ref_lists, &thread_results, t, start, end, &symbol_name]() {
            for (size_t i = start; i < end; ++i) {
                const auto* ptr = ref_lists[i];
                for (const auto& item : *ptr) {
                    if (item.symbol_name == symbol_name) {
                        thread_results[t].push_back(item);
                    }
                }
            }
        });
    }

    for (auto& w : workers) {
        if (w.joinable()) {
            w.join();
        }
    }

    std::vector<ReferenceItem> total_matches;
    for (auto& res : thread_results) {
        total_matches.insert(total_matches.end(),
                             std::make_move_iterator(res.begin()),
                             std::make_move_iterator(res.end()));
    }
    return total_matches;
}

bool SymbolReferenceStore::has_usr(const std::string& usr) const {
    if (usr.empty()) return false;
    std::shared_lock<std::shared_mutex> lock(m_index_mutex);
    return m_usr_references.find(usr) != m_usr_references.end();
}

size_t SymbolReferenceStore::symbol_count() const {
    std::shared_lock<std::shared_mutex> lock(m_index_mutex);
    return m_usr_references.size();
}

size_t SymbolReferenceStore::reference_count() const {
    std::shared_lock<std::shared_mutex> lock(m_index_mutex);
    size_t count = 0;
    for (const auto& [_, refs] : m_usr_references) {
        count += refs.size();
    }
    return count;
}

void SymbolReferenceStore::clear() {
    std::unique_lock<std::shared_mutex> lock(m_index_mutex);
    m_usr_references.clear();
    m_file_to_usrs.clear();
}

bool SymbolReferenceStore::save_to_file(const std::filesystem::path& file_path, const std::unordered_map<std::string, int64_t>& file_timestamps) const {
    try {
        nlohmann::json root;
        root["version"] = 1;

        nlohmann::json files_json = nlohmann::json::object();
        for (const auto& [f, ts] : file_timestamps) {
            files_json[sanitize_utf8(f)] = ts;
        }
        root["files"] = std::move(files_json);

        std::shared_lock<std::shared_mutex> lock(m_index_mutex);

        nlohmann::json symbols_json = nlohmann::json::object();
        for (const auto& [usr, items] : m_usr_references) {
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& item : items) {
                nlohmann::json obj;
                obj["file"] = sanitize_utf8(item.file_path);
                obj["line"] = item.line;
                obj["col"] = item.column;
                obj["kind"] = static_cast<int>(item.kind);
                obj["name"] = sanitize_utf8(item.symbol_name);
                obj["preview"] = sanitize_utf8(item.line_preview);
                arr.push_back(std::move(obj));
            }
            symbols_json[sanitize_utf8(usr)] = std::move(arr);
        }
        root["symbols"] = std::move(symbols_json);

        std::error_code ec;
        std::filesystem::create_directories(file_path.parent_path(), ec);

        std::ofstream ofs(file_path);
        if (!ofs.is_open()) {
            return false;
        }
        std::string dumped = root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
        ofs << dumped;
        return static_cast<bool>(ofs);
    } catch (const std::exception& e) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << _("[SymbolReferenceStore] Fehler beim Speichern des Index-Caches: ") << e.what() << std::endl;
        return false;
    } catch (...) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << _("[SymbolReferenceStore] Unbekannter Fehler beim Speichern des Index-Caches.") << std::endl;
        return false;
    }
}

bool SymbolReferenceStore::load_from_file(const std::filesystem::path& file_path, std::unordered_map<std::string, int64_t>& out_file_timestamps) {
    if (!std::filesystem::exists(file_path)) {
        return false;
    }

    std::ifstream ifs(file_path);
    if (!ifs.is_open()) {
        return false;
    }

    nlohmann::json root;
    try {
        ifs >> root;
    } catch (...) {
        return false;
    }

    if (!root.is_object()) {
        return false;
    }

    std::unordered_map<std::string, int64_t> loaded_timestamps;
    if (root.contains("files") && root["files"].is_object()) {
        for (auto it = root["files"].begin(); it != root["files"].end(); ++it) {
            if (it.value().is_number_integer()) {
                loaded_timestamps[it.key()] = it.value().get<int64_t>();
            }
        }
    }

    std::unique_lock<std::shared_mutex> lock(m_index_mutex);
    m_usr_references.clear();
    m_file_to_usrs.clear();

    if (root.contains("symbols") && root["symbols"].is_object()) {
        for (auto it = root["symbols"].begin(); it != root["symbols"].end(); ++it) {
            const std::string& usr = it.key();
            if (!it.value().is_array()) continue;

            auto& ref_vec = m_usr_references[usr];
            for (const auto& el : it.value()) {
                if (!el.is_object()) continue;
                ReferenceItem item;
                item.file_path = el.value("file", "");
                item.line = el.value("line", 0);
                item.column = el.value("col", 0);
                item.kind = static_cast<ReferenceKind>(el.value("kind", static_cast<int>(ReferenceKind::Other)));
                item.symbol_name = el.value("name", "");
                item.line_preview = el.value("preview", "");

                m_file_to_usrs[item.file_path].insert(usr);
                ref_vec.push_back(std::move(item));
            }
        }
    }

    out_file_timestamps = std::move(loaded_timestamps);
    return true;
}

static std::string cx_to_string_disposed(CXString cxstr) {
    if (!cxstr.data) return "";
    std::string result(clang_getCString(cxstr));
    clang_disposeString(cxstr);
    return result;
}

// ================================================================================
// ClangNavigator Implementierung
// ================================================================================

ClangNavigator::ClangNavigator(const std::filesystem::path& project_root)
    : m_project_root(project_root),
      m_stop_worker(false),
      m_indexing_active(false) {
    m_index = clang_createIndex(0, 0);
    m_worker_thread = std::thread(&ClangNavigator::indexer_worker_loop, this);

    if (!m_project_root.empty() && std::filesystem::exists(m_project_root)) {
        start_indexing_async();
    }
}

ClangNavigator::~ClangNavigator() {
    m_stop_worker.store(true);
    m_queue_cv.notify_all();
    if (m_worker_thread.joinable()) {
        m_worker_thread.join();
    }

    {
        std::lock_guard<std::mutex> lock(m_tu_mutex);
        for (auto& pair : m_translation_units) {
            if (pair.second) {
                clang_disposeTranslationUnit(pair.second);
            }
        }
        m_translation_units.clear();
    }

    {
        std::lock_guard<std::mutex> lock(m_indexer_tu_mutex);
        for (auto& pair : m_indexer_translation_units) {
            if (pair.second) {
                clang_disposeTranslationUnit(pair.second);
            }
        }
        m_indexer_translation_units.clear();
    }

    if (m_index) {
        clang_disposeIndex(m_index);
        m_index = nullptr;
    }
}

std::filesystem::path ClangNavigator::get_index_file_path() const {
    if (m_project_root.empty()) {
        return {};
    }
    return m_project_root / ".orchestrator" / "symbol_index.json";
}

bool ClangNavigator::load_index_cache() {
    auto path = get_index_file_path();
    if (path.empty() || !std::filesystem::exists(path)) {
        return false;
    }
    std::unordered_map<std::string, int64_t> loaded_stamps;
    if (m_ref_store.load_from_file(path, loaded_stamps)) {
        std::lock_guard<std::mutex> lock(m_timestamps_mutex);
        m_file_timestamps = std::move(loaded_stamps);
        return true;
    }
    return false;
}

bool ClangNavigator::save_index_cache() const {
    auto path = get_index_file_path();
    if (path.empty()) {
        return false;
    }
    std::unordered_map<std::string, int64_t> current_stamps;
    {
        std::lock_guard<std::mutex> lock(m_timestamps_mutex);
        current_stamps = m_file_timestamps;
    }
    return m_ref_store.save_to_file(path, current_stamps);
}

void ClangNavigator::set_project_root(const std::filesystem::path& root) {
    m_project_root = root;
    
    {
        std::lock_guard<std::mutex> lock(m_tu_mutex);
        for (auto& pair : m_translation_units) {
            if (pair.second) {
                clang_disposeTranslationUnit(pair.second);
            }
        }
        m_translation_units.clear();
    }
    clear_reference_index();

    {
        std::lock_guard<std::mutex> lock(m_timestamps_mutex);
        m_file_timestamps.clear();
    }

    start_indexing_async();
}

void ClangNavigator::clear_reference_index() {
    m_ref_store.clear();
}

void ClangNavigator::start_indexing_async() {
    {
        std::lock_guard<std::mutex> lock(m_queue_mutex);
        IndexTask task;
        task.type = IndexTask::Type::FullProject;
        m_task_queue.push(task);
    }
    m_queue_cv.notify_one();
}

void ClangNavigator::update_file_async(const std::string& file_path, const std::string& file_content) {
    if (file_path.empty()) return;
    std::string abs_path = std::filesystem::absolute(file_path).string();
    {
        std::lock_guard<std::mutex> lock(m_queue_mutex);
        IndexTask task;
        task.type = IndexTask::Type::SingleFile;
        task.file_path = abs_path;
        task.file_content = file_content;
        m_task_queue.push(task);
    }
    m_queue_cv.notify_one();
}

/**
 * @brief Sammelt alle C++ Quell- und Header-Dateien innerhalb des Projektverzeichnisses,
 *        wobei versteckte Ordner (z. B. .orchestrator, .git) strikt ignoriert werden.
 */
std::vector<std::string> ClangNavigator::discover_project_files() const {
    std::vector<std::string> files;
    if (m_project_root.empty() || !std::filesystem::exists(m_project_root)) {
        return files;
    }

    auto is_cpp_ext = [](const std::filesystem::path& p) {
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        return ext == ".cpp" || ext == ".cc" || ext == ".cxx" ||
               ext == ".h" || ext == ".hpp" || ext == ".hxx" || ext == ".hh";
    };

    try {
        for (auto it = std::filesystem::recursive_directory_iterator(m_project_root, std::filesystem::directory_options::skip_permission_denied);
             it != std::filesystem::recursive_directory_iterator(); ++it) {
            if (it->is_directory()) {
                std::string dirname = it->path().filename().string();
                // Versteckte Ordner (beginnend mit Punkt) niemals durchsuchen
                if (!dirname.empty() && dirname[0] == '.') {
                    it.disable_recursion_pending();
                    continue;
                }
                if (dirname == "build" || dirname == "docs" || dirname == "bin" || dirname == "lib" || dirname == "third_party") {
                    it.disable_recursion_pending();
                    continue;
                }
            }

            if (it->is_regular_file()) {
                const auto& path = it->path();
                bool in_hidden = false;
                for (const auto& part : path) {
                    std::string s = part.string();
                    if (!s.empty() && s[0] == '.' && s != "." && s != "..") {
                        in_hidden = true;
                        break;
                    }
                }
                if (in_hidden) continue;

                if (is_cpp_ext(path)) {
                    files.push_back(std::filesystem::absolute(path).string());
                }
            }
        }
    } catch (const std::exception& e) {
        // ToDo: Noch auf neues Log System umstellen
        std::cerr << _("[ClangNavigator] Fehler bei discover_project_files: ") << e.what() << std::endl;
    }

    std::sort(files.begin(), files.end());
    return files;
}

std::string ClangNavigator::extract_line_preview(const std::string& file_path, unsigned int line_number) const {
    if (line_number == 0) return "";
    std::ifstream file(file_path);
    if (!file.is_open()) return "";

    std::string line;
    unsigned int current = 0;
    while (std::getline(file, line)) {
        ++current;
        if (current == line_number) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            size_t start = line.find_first_not_of(" \t");
            if (start != std::string::npos) {
                line = line.substr(start);
            }
            if (line.size() > 140) {
                line = line.substr(0, 140) + "...";
            }
            return line;
        }
    }
    return "";
}

void ClangNavigator::index_file_with_index(CXIndex idx, const std::string& file_path, const std::string& file_content) {
    std::string abs_path = std::filesystem::absolute(file_path).string();
    m_ref_store.clear_file(abs_path);

    std::vector<std::string> file_lines;
    if (!file_content.empty()) {
        std::istringstream stream(file_content);
        std::string line;
        while (std::getline(stream, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            file_lines.push_back(line);
        }
    } else {
        std::ifstream ifs(abs_path);
        if (ifs.is_open()) {
            std::string line;
            while (std::getline(ifs, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                file_lines.push_back(line);
            }
        }
    }

    std::vector<std::string> arg_strings = get_compiler_args_strings();
    std::vector<const char*> args;
    args.reserve(arg_strings.size());
    for (const auto& s : arg_strings) {
        args.push_back(s.c_str());
    }

    std::vector<CXUnsavedFile> unsaved_files;
    if (!file_content.empty()) {
        CXUnsavedFile unsaved;
        unsaved.Filename = abs_path.c_str();
        unsaved.Contents = file_content.c_str();
        unsaved.Length = file_content.size();
        unsaved_files.push_back(unsaved);
    }

    CXTranslationUnit tu = nullptr;
    CXErrorCode err = clang_parseTranslationUnit2(
        idx,
        abs_path.c_str(),
        args.data(), static_cast<int>(args.size()),
        unsaved_files.empty() ? nullptr : unsaved_files.data(),
        static_cast<unsigned int>(unsaved_files.size()),
        clang_defaultEditingTranslationUnitOptions(),
        &tu
    );

    if (err != CXError_Success || !tu) {
        return;
    }

    struct VisitorContext {
        std::string current_file;
        const std::vector<std::string>* file_lines;
        std::vector<std::pair<std::string, ReferenceItem>> collected;
    } ctx;

    ctx.current_file = abs_path;
    ctx.file_lines = &file_lines;

    clang_visitChildren(
        clang_getTranslationUnitCursor(tu),
        [](CXCursor cursor, CXCursor parent, CXClientData client_data) -> CXChildVisitResult {
            auto* context = static_cast<VisitorContext*>(client_data);

            CXSourceLocation loc = clang_getCursorLocation(cursor);
            CXFile file;
            unsigned int line = 0, col = 0;
            clang_getSpellingLocation(loc, &file, &line, &col, nullptr);

            if (!file) return CXChildVisit_Continue;

            std::string cursor_file = cx_to_string_disposed(clang_getFileName(file));
            if (cursor_file != context->current_file) {
                return CXChildVisit_Continue;
            }

            CXCursor referenced = clang_getCursorReferenced(cursor);
            CXCursor target = clang_Cursor_isNull(referenced) ? cursor : referenced;

            std::string target_usr = cx_to_string_disposed(clang_getCursorUSR(target));
            if (target_usr.empty()) {
                return CXChildVisit_Recurse;
            }

            std::string symbol_name = cx_to_string_disposed(clang_getCursorSpelling(target));
            if (symbol_name.empty()) {
                symbol_name = cx_to_string_disposed(clang_getCursorSpelling(cursor));
            }
            if (symbol_name.empty()) {
                return CXChildVisit_Recurse;
            }

            CXCursorKind kind = clang_getCursorKind(cursor);
            ReferenceKind ref_kind = ReferenceKind::Other;

            if (clang_isDeclaration(kind)) {
                if (clang_isCursorDefinition(cursor)) {
                    ref_kind = ReferenceKind::Definition;
                } else {
                    ref_kind = ReferenceKind::Declaration;
                }
            } else if (kind == CXCursor_CallExpr || kind == CXCursor_MemberRefExpr ||
                       kind == CXCursor_CXXMethod || kind == CXCursor_Constructor) {
                ref_kind = ReferenceKind::Call;
            } else if (clang_isReference(kind) || kind == CXCursor_TypeRef || kind == CXCursor_TemplateRef ||
                       kind == CXCursor_NamespaceRef) {
                ref_kind = ReferenceKind::TypeRef;
            } else if (kind == CXCursor_DeclRefExpr) {
                CXCursorKind parent_kind = clang_getCursorKind(parent);
                if (parent_kind == CXCursor_UnaryOperator || parent_kind == CXCursor_CompoundAssignOperator) {
                    ref_kind = ReferenceKind::Write;
                } else if (parent_kind == CXCursor_BinaryOperator) {
                    CXSourceLocation p_loc = clang_getCursorLocation(parent);
                    unsigned int p_line = 0, p_col = 0;
                    clang_getSpellingLocation(p_loc, nullptr, &p_line, &p_col, nullptr);
                    if (line == p_line && col <= p_col + 2) {
                        ref_kind = ReferenceKind::Write;
                    } else {
                        ref_kind = ReferenceKind::Read;
                    }
                } else {
                    ref_kind = ReferenceKind::Read;
                }
            }

            std::string preview = "";
            if (context->file_lines && line > 0 && line <= context->file_lines->size()) {
                preview = (*context->file_lines)[line - 1];
                size_t start = preview.find_first_not_of(" \t");
                if (start != std::string::npos) {
                    preview = preview.substr(start);
                }
                if (preview.size() > 140) {
                    preview = preview.substr(0, 140) + "...";
                }
            }

            ReferenceItem item;
            item.file_path = context->current_file;
            item.line = static_cast<int>(line);
            item.column = static_cast<int>(col);
            item.kind = ref_kind;
            item.symbol_name = symbol_name;
            item.line_preview = preview;

            context->collected.push_back({target_usr, item});

            return CXChildVisit_Recurse;
        },
        &ctx
    );

    clang_disposeTranslationUnit(tu);
    m_ref_store.add_references_for_file(abs_path, ctx.collected);
}

void ClangNavigator::index_single_file(const std::string& file_path, const std::string& file_content) {
    std::string abs_path = std::filesystem::absolute(file_path).string();
    
    std::lock_guard<std::mutex> tu_lock(m_indexer_tu_mutex);
    auto it = m_indexer_translation_units.find(abs_path);
    if (it != m_indexer_translation_units.end() && it->second != nullptr) {
        m_ref_store.clear_file(abs_path);

        std::vector<std::string> file_lines;
        if (!file_content.empty()) {
            std::istringstream stream(file_content);
            std::string line;
            while (std::getline(stream, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                file_lines.push_back(line);
            }
        } else {
            std::ifstream ifs(abs_path);
            if (ifs.is_open()) {
                std::string line;
                while (std::getline(ifs, line)) {
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    file_lines.push_back(line);
                }
            }
        }

        CXTranslationUnit tu = it->second;
        if (!file_content.empty()) {
            CXUnsavedFile unsaved;
            unsaved.Filename = abs_path.c_str();
            unsaved.Contents = file_content.c_str();
            unsaved.Length = file_content.size();
            clang_reparseTranslationUnit(tu, 1, &unsaved, clang_defaultReparseOptions(tu));
        } else {
            clang_reparseTranslationUnit(tu, 0, nullptr, clang_defaultReparseOptions(tu));
        }

        struct VisitorContext {
            std::string current_file;
            const std::vector<std::string>* file_lines;
            std::vector<std::pair<std::string, ReferenceItem>> collected;
        } ctx;

        ctx.current_file = abs_path;
        ctx.file_lines = &file_lines;

        clang_visitChildren(
            clang_getTranslationUnitCursor(tu),
            [](CXCursor cursor, CXCursor parent, CXClientData client_data) -> CXChildVisitResult {
                auto* context = static_cast<VisitorContext*>(client_data);

                CXSourceLocation loc = clang_getCursorLocation(cursor);
                CXFile file;
                unsigned int line = 0, col = 0;
                clang_getSpellingLocation(loc, &file, &line, &col, nullptr);
                if (!file) return CXChildVisit_Continue;

                std::string cursor_file = cx_to_string_disposed(clang_getFileName(file));
                if (cursor_file != context->current_file) return CXChildVisit_Continue;

                CXCursor referenced = clang_getCursorReferenced(cursor);
                CXCursor target = clang_Cursor_isNull(referenced) ? cursor : referenced;

                std::string target_usr = cx_to_string_disposed(clang_getCursorUSR(target));
                if (target_usr.empty()) return CXChildVisit_Recurse;

                std::string symbol_name = cx_to_string_disposed(clang_getCursorSpelling(target));
                if (symbol_name.empty()) symbol_name = cx_to_string_disposed(clang_getCursorSpelling(cursor));
                if (symbol_name.empty()) return CXChildVisit_Recurse;

                CXCursorKind kind = clang_getCursorKind(cursor);
                ReferenceKind ref_kind = ReferenceKind::Other;

                if (clang_isDeclaration(kind)) {
                    ref_kind = clang_isCursorDefinition(cursor) ? ReferenceKind::Definition : ReferenceKind::Declaration;
                } else if (kind == CXCursor_CallExpr || kind == CXCursor_MemberRefExpr ||
                           kind == CXCursor_CXXMethod || kind == CXCursor_Constructor) {
                    ref_kind = ReferenceKind::Call;
                } else if (clang_isReference(kind) || kind == CXCursor_TypeRef || kind == CXCursor_TemplateRef ||
                           kind == CXCursor_NamespaceRef) {
                    ref_kind = ReferenceKind::TypeRef;
                } else if (kind == CXCursor_DeclRefExpr) {
                    CXCursorKind parent_kind = clang_getCursorKind(parent);
                    if (parent_kind == CXCursor_UnaryOperator || parent_kind == CXCursor_CompoundAssignOperator) {
                        ref_kind = ReferenceKind::Write;
                    } else if (parent_kind == CXCursor_BinaryOperator) {
                        CXSourceLocation p_loc = clang_getCursorLocation(parent);
                        unsigned int p_line = 0, p_col = 0;
                        clang_getSpellingLocation(p_loc, nullptr, &p_line, &p_col, nullptr);
                        ref_kind = (line == p_line && col <= p_col + 2) ? ReferenceKind::Write : ReferenceKind::Read;
                    } else {
                        ref_kind = ReferenceKind::Read;
                    }
                }

                std::string preview = "";
                if (context->file_lines && line > 0 && line <= context->file_lines->size()) {
                    preview = (*context->file_lines)[line - 1];
                    size_t start = preview.find_first_not_of(" \t");
                    if (start != std::string::npos) preview = preview.substr(start);
                    if (preview.size() > 140) preview = preview.substr(0, 140) + "...";
                }

                ReferenceItem item;
                item.file_path = context->current_file;
                item.line = static_cast<int>(line);
                item.column = static_cast<int>(col);
                item.kind = ref_kind;
                item.symbol_name = symbol_name;
                item.line_preview = preview;

                context->collected.push_back({target_usr, item});
                return CXChildVisit_Recurse;
            },
            &ctx
        );

        m_ref_store.add_references_for_file(abs_path, ctx.collected);
    } else {
        index_file_with_index(m_index, file_path, file_content);
    }
}

void ClangNavigator::indexer_worker_loop() {
    while (!m_stop_worker.load()) {
        IndexTask current_task;
        {
            std::unique_lock<std::mutex> lock(m_queue_mutex);
            m_queue_cv.wait(lock, [this]() {
                return m_stop_worker.load() || !m_task_queue.empty();
            });

            if (m_stop_worker.load()) {
                break;
            }

            current_task = m_task_queue.front();
            m_task_queue.pop();

            while (!m_task_queue.empty() &&
                   m_task_queue.front().type == IndexTask::Type::SingleFile &&
                   m_task_queue.front().file_path == current_task.file_path) {
                current_task = m_task_queue.front();
                m_task_queue.pop();
            }
        }

        m_indexing_active.store(true);

        if (current_task.type == IndexTask::Type::FullProject) {
            bool need_load = false;
            {
                std::lock_guard<std::mutex> lock(m_timestamps_mutex);
                need_load = m_file_timestamps.empty();
            }
            if (need_load) {
                if (load_index_cache()) {
                    size_t sym_count = m_ref_store.symbol_count();
                    size_t ref_count = m_ref_store.reference_count();
                    Glib::signal_idle().connect([sym_count, ref_count]() {
						// ToDo Internationalisierung noch einbauen.
                        core::LogManager::getInstance().logInfo(
                            "Symbol-Index aus Cache geladen: " + std::to_string(sym_count) +
                            " Symbole, " + std::to_string(ref_count) + " Referenzen."
                        );
                        return false;
                    });
                }
            }

            std::vector<std::string> all_files = discover_project_files();
            std::unordered_set<std::string> current_file_set(all_files.begin(), all_files.end());

            bool store_modified = false;
            {
                std::lock_guard<std::mutex> lock(m_timestamps_mutex);
                for (auto it = m_file_timestamps.begin(); it != m_file_timestamps.end();) {
                    if (current_file_set.find(it->first) == current_file_set.end()) {
                        m_ref_store.clear_file(it->first);
                        it = m_file_timestamps.erase(it);
                        store_modified = true;
                    } else {
                        ++it;
                    }
                }
            }

            std::vector<std::string> files_to_index;
            {
                std::lock_guard<std::mutex> lock(m_timestamps_mutex);
                for (const auto& file_path : all_files) {
                    int64_t current_mtime = get_file_modification_time(file_path);
                    auto it = m_file_timestamps.find(file_path);
                    if (it == m_file_timestamps.end() || current_mtime > it->second) {
                        files_to_index.push_back(file_path);
                    }
                }
            }

            size_t total_to_scan = files_to_index.size();

            if (total_to_scan == 0 && !store_modified && m_ref_store.symbol_count() > 0) {
                size_t sym_count = m_ref_store.symbol_count();
                size_t ref_count = m_ref_store.reference_count();

                Glib::signal_idle().connect([this, sym_count, ref_count]() {
                    m_signal_indexing_finished.emit(sym_count, ref_count);
                    return false;
                });

                m_indexing_active.store(false);
                continue;
            }

            if (total_to_scan > 0) {
                if (total_to_scan == all_files.size()) {
                    std::lock_guard<std::mutex> tu_lock(m_indexer_tu_mutex);
                    for (auto& pair : m_indexer_translation_units) {
                        if (pair.second) {
                            clang_disposeTranslationUnit(pair.second);
                        }
                    }
                    m_indexer_translation_units.clear();
                }

                unsigned int num_workers = get_optimal_thread_count();
                num_workers = std::min(num_workers, static_cast<unsigned int>(total_to_scan));

                std::atomic<size_t> next_file_idx{0};
                std::atomic<size_t> completed_files{0};
                std::vector<std::thread> workers;
                workers.reserve(num_workers);

                for (unsigned int w = 0; w < num_workers; ++w) {
                    workers.emplace_back([this, &files_to_index, total_to_scan, &next_file_idx, &completed_files]() {
                        CXIndex thread_index = clang_createIndex(0, 0);

                        while (!m_stop_worker.load()) {
                            size_t idx = next_file_idx.fetch_add(1);
                            if (idx >= total_to_scan) {
                                break;
                            }

                            const std::string& f = files_to_index[idx];
                            index_file_with_index(thread_index, f, "");

                            int64_t mtime = get_file_modification_time(f);
                            {
                                std::lock_guard<std::mutex> lock(m_timestamps_mutex);
                                m_file_timestamps[f] = mtime;
                            }

                            size_t done = completed_files.fetch_add(1) + 1;
                            int progress_pct = static_cast<int>((done * 100) / total_to_scan);

                            Glib::signal_idle().connect([this, f, progress_pct]() {
                                m_signal_indexing_progress.emit(f, progress_pct);
                                return false;
                            });
                        }

                        clang_disposeIndex(thread_index);
                    });
                }

                for (auto& worker : workers) {
                    if (worker.joinable()) {
                        worker.join();
                    }
                }
            }

            save_index_cache();

            size_t sym_count = m_ref_store.symbol_count();
            size_t ref_count = m_ref_store.reference_count();

            Glib::signal_idle().connect([this, sym_count, ref_count]() {
                m_signal_indexing_finished.emit(sym_count, ref_count);
                return false;
            });

        } else if (current_task.type == IndexTask::Type::SingleFile) {
            index_single_file(current_task.file_path, current_task.file_content);

            int64_t mtime = get_file_modification_time(current_task.file_path);
            {
                std::lock_guard<std::mutex> lock(m_timestamps_mutex);
                m_file_timestamps[current_task.file_path] = mtime;
            }

            save_index_cache();

            size_t sym_count = m_ref_store.symbol_count();
            size_t ref_count = m_ref_store.reference_count();

            Glib::signal_idle().connect([this, sym_count, ref_count]() {
                m_signal_indexing_finished.emit(sym_count, ref_count);
                return false;
            });
        }

        m_indexing_active.store(false);
    }
}

std::string ClangNavigator::resolve_source_file(const std::string& file_path) {
    std::filesystem::path p(file_path);
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    if (ext == ".hpp" || ext == ".h" || ext == ".hxx" || ext == ".hh") {
        std::filesystem::path cpp_path = p;
        cpp_path.replace_extension(".cpp");
        if (std::filesystem::exists(cpp_path)) {
            return std::filesystem::absolute(cpp_path).string();
        }
        cpp_path.replace_extension(".cc");
        if (std::filesystem::exists(cpp_path)) {
            return std::filesystem::absolute(cpp_path).string();
        }

        std::string path_str = p.string();
        size_t inc_pos = path_str.find("/include/");
        if (inc_pos != std::string::npos) {
            std::string src_path_str = path_str;
            src_path_str.replace(inc_pos, 9, "/src/");
            std::filesystem::path src_p(src_path_str);
            src_p.replace_extension(".cpp");
            if (std::filesystem::exists(src_p)) {
                return std::filesystem::absolute(src_p).string();
            }
            src_p.replace_extension(".cc");
            if (std::filesystem::exists(src_p)) {
                return std::filesystem::absolute(src_p).string();
            }
        }
    }
    return std::filesystem::absolute(file_path).string();
}

std::vector<std::string> ClangNavigator::get_compiler_args_strings() {
    static std::vector<std::string> base_args_storage;
    static std::once_flag init_flag;

    std::call_once(init_flag, []() {
        base_args_storage.push_back("-std=c++17");
        base_args_storage.push_back("-x");
        base_args_storage.push_back("c++");

        FILE* res_pipe = popen("clang -print-resource-dir 2>/dev/null", "r");
        if (res_pipe) {
            char buffer[256];
            if (fgets(buffer, sizeof(buffer), res_pipe) != nullptr) {
                std::string res_dir = buffer;
                res_dir.erase(res_dir.find_last_not_of("\n\r\t") + 1);
                if (!res_dir.empty()) {
                    base_args_storage.push_back("-resource-dir");
                    base_args_storage.push_back(res_dir);
                }
            }
            pclose(res_pipe);
        }

        FILE* pipe = popen("pkg-config --cflags gtkmm-4.0 gtksourceview-5 libcurl 2>/dev/null", "r");
        if (pipe) {
            char buffer[256];
            std::string flags;
            while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
                flags += buffer;
            }
            pclose(pipe);

            std::istringstream iss(flags);
            std::string flag;
            while (iss >> flag) {
                base_args_storage.push_back(flag);
            }
        }
    });

    std::vector<std::string> active_args = base_args_storage;

    if (!m_project_root.empty()) {
        active_args.push_back("-I" + m_project_root.string());

        auto add_recursive_subdirs = [](const std::filesystem::path& base_dir, std::vector<std::string>& storage) {
            if (std::filesystem::exists(base_dir) && std::filesystem::is_directory(base_dir)) {
                storage.push_back("-I" + base_dir.string());
                try {
                    for (auto it = std::filesystem::recursive_directory_iterator(base_dir);
                         it != std::filesystem::recursive_directory_iterator(); ++it) {
                        if (it->is_directory()) {
                            std::string fn = it->path().filename().string();
                            if (!fn.empty() && fn[0] == '.') {
                                it.disable_recursion_pending();
                                continue;
                            }
                            storage.push_back("-I" + it->path().string());
                        }
                    }
                } catch (...) {}
            }
        };

        add_recursive_subdirs(m_project_root / "include", active_args);
        add_recursive_subdirs(m_project_root / "src", active_args);
    } else {
        active_args.push_back("-Iinclude");
        active_args.push_back("-Isrc");
    }

    return active_args;
}

CXTranslationUnit ClangNavigator::get_or_create_translation_unit(const std::string& file_path, const std::string& file_content) {
    std::string abs_file_path = std::filesystem::absolute(file_path).string();
    std::string target_file = resolve_source_file(abs_file_path);

    std::lock_guard<std::mutex> lock(m_tu_mutex);
    auto it = m_translation_units.find(target_file);
    
    CXUnsavedFile unsaved;
    unsaved.Filename = abs_file_path.c_str();
    unsaved.Contents = file_content.c_str();
    unsaved.Length = file_content.size();

    if (it != m_translation_units.end() && it->second != nullptr) {
        clang_reparseTranslationUnit(it->second, 1, &unsaved, clang_defaultReparseOptions(it->second));
        return it->second;
    }

    std::vector<std::string> arg_strings = get_compiler_args_strings();
    std::vector<const char*> args;
    args.reserve(arg_strings.size());
    for (const auto& s : arg_strings) {
        args.push_back(s.c_str());
    }

    CXTranslationUnit tu = nullptr;
    CXErrorCode result = clang_parseTranslationUnit2(
        m_index,
        target_file.c_str(),
        args.data(), static_cast<int>(args.size()),
        &unsaved, 1,
        clang_defaultEditingTranslationUnitOptions(),
        &tu
    );

    if (result == CXError_Success && tu) {
        m_translation_units[target_file] = tu;
        return tu;
    }

    return nullptr;
}

NavigationResult ClangNavigator::find_declaration(const std::string& current_file, int line, int column, const std::string& file_content) {
    std::string abs_current = std::filesystem::absolute(current_file).string();
    CXTranslationUnit tu = get_or_create_translation_unit(abs_current, file_content);
    if (!tu) return {};

    CXFile file = clang_getFile(tu, abs_current.c_str());
    if (!file) return {};
    
    CXSourceLocation loc = clang_getLocation(tu, file, line, column);
    CXCursor cursor = clang_getCursor(tu, loc);

    CXCursor target = cursor;
    CXCursor referenced = clang_getCursorReferenced(cursor);
    if (!clang_Cursor_isNull(referenced)) {
        target = referenced;
    }

    CXSourceLocation def_loc = clang_getCursorLocation(target);
    CXFile def_file;
    unsigned int def_line = 0, def_col = 0;
    clang_getSpellingLocation(def_loc, &def_file, &def_line, &def_col, nullptr);

    if (def_file) {
        CXString filename_str = clang_getFileName(def_file);
        std::string fpath = clang_getCString(filename_str);
        clang_disposeString(filename_str);

        std::filesystem::path p(fpath);
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

        if (!fpath.empty() && (ext == ".hpp" || ext == ".h" || ext == ".hxx" || ext == ".hh")) {
            NavigationResult res;
            res.file_path = fpath;
            res.line = static_cast<int>(def_line);
            res.column = static_cast<int>(def_col);
            res.success = true;
            return res;
        }
    }

    std::string target_usr = cx_to_string_disposed(clang_getCursorUSR(target));
    if (!target_usr.empty()) {
        struct Ctx {
            std::string usr;
            NavigationResult best_res;
            bool found = false;
        } ctx;
        ctx.usr = target_usr;

        clang_visitChildren(
            clang_getTranslationUnitCursor(tu),
            [](CXCursor c, CXCursor, CXClientData client_data) {
                auto* context = static_cast<Ctx*>(client_data);
                
                if (!clang_isCursorDefinition(c)) {
                    std::string c_usr = cx_to_string_disposed(clang_getCursorUSR(c));
                    if (c_usr == context->usr) {
                        CXSourceLocation cloc = clang_getCursorLocation(c);
                        CXFile cfile;
                        unsigned int cline = 0, ccol = 0;
                        clang_getSpellingLocation(cloc, &cfile, &cline, &ccol, nullptr);

                        if (cfile) {
                            std::string fpath = cx_to_string_disposed(clang_getFileName(cfile));
                            if (!fpath.empty()) {
                                std::filesystem::path p(fpath);
                                std::string ext = p.extension().string();
                                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

                                NavigationResult r;
                                r.file_path = fpath;
                                r.line = static_cast<int>(cline);
                                r.column = static_cast<int>(ccol);
                                r.success = true;

                                if (ext == ".hpp" || ext == ".h" || ext == ".hxx" || ext == ".hh") {
                                    context->best_res = r;
                                    context->found = true;
                                    return CXChildVisit_Break;
                                }
                                if (!context->best_res.success) {
                                    context->best_res = r;
                                }
                            }
                        }
                    }
                }
                return CXChildVisit_Recurse;
            },
            &ctx
        );

        if (ctx.found || ctx.best_res.success) {
            return ctx.best_res;
        }
    }

    if (def_file) {
        CXString filename_str = clang_getFileName(def_file);
        NavigationResult res;
        res.file_path = clang_getCString(filename_str);
        clang_disposeString(filename_str);
        res.line = static_cast<int>(def_line);
        res.column = static_cast<int>(def_col);
        res.success = !res.file_path.empty();
        return res;
    }

    return {};
}

NavigationResult ClangNavigator::find_implementation(const std::string& current_file, int line, int column, const std::string& file_content) {
    std::string abs_current = std::filesystem::absolute(current_file).string();
    CXTranslationUnit tu = get_or_create_translation_unit(abs_current, file_content);
    if (!tu) return {};

    CXFile file = clang_getFile(tu, abs_current.c_str());
    if (!file) return {};

    CXSourceLocation loc = clang_getLocation(tu, file, line, column);
    CXCursor cursor = clang_getCursor(tu, loc);

    CXCursor target = cursor;
    CXCursor referenced = clang_getCursorReferenced(cursor);
    if (!clang_Cursor_isNull(referenced)) {
        target = referenced;
    }

    CXCursor definition = clang_getCursorDefinition(target);
    if (!clang_Cursor_isNull(definition)) {
        CXSourceLocation def_loc = clang_getCursorLocation(definition);
        CXFile def_file;
        unsigned int def_line = 0, def_col = 0;
        clang_getSpellingLocation(def_loc, &def_file, &def_line, &def_col, nullptr);
        if (def_file) {
            std::string fpath = cx_to_string_disposed(clang_getFileName(def_file));
            if (!fpath.empty()) {
                std::filesystem::path p(fpath);
                std::string ext = p.extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

                NavigationResult res;
                res.file_path = fpath;
                res.line = static_cast<int>(def_line);
                res.column = static_cast<int>(def_col);
                res.success = true;

                if (ext == ".cpp" || ext == ".cc" || ext == ".cxx") {
                    return res;
                }
            }
        }
    }

    std::string target_usr = cx_to_string_disposed(clang_getCursorUSR(target));
    if (!target_usr.empty()) {
        struct Ctx {
            std::string usr;
            NavigationResult best_res;
            bool found = false;
        } ctx;
        ctx.usr = target_usr;

        clang_visitChildren(
            clang_getTranslationUnitCursor(tu),
            [](CXCursor c, CXCursor, CXClientData client_data) {
                auto* context = static_cast<Ctx*>(client_data);
                
                if (clang_isCursorDefinition(c)) {
                    std::string c_usr = cx_to_string_disposed(clang_getCursorUSR(c));
                    if (c_usr == context->usr) {
                        CXSourceLocation cloc = clang_getCursorLocation(c);
                        CXFile cfile;
                        unsigned int cline = 0, ccol = 0;
                        clang_getSpellingLocation(cloc, &cfile, &cline, &ccol, nullptr);

                        if (cfile) {
                            std::string fpath = cx_to_string_disposed(clang_getFileName(cfile));
                            if (!fpath.empty()) {
                                std::filesystem::path p(fpath);
                                std::string ext = p.extension().string();
                                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

                                NavigationResult r;
                                r.file_path = fpath;
                                r.line = static_cast<int>(cline);
                                r.column = static_cast<int>(ccol);
                                r.success = true;

                                if (ext == ".cpp" || ext == ".cc" || ext == ".cxx") {
                                    context->best_res = r;
                                    context->found = true;
                                    return CXChildVisit_Break;
                                }
                                if (!context->best_res.success) {
                                    context->best_res = r;
                                }
                            }
                        }
                    }
                }
                return CXChildVisit_Recurse;
            },
            &ctx
        );

        if (ctx.found || ctx.best_res.success) {
            return ctx.best_res;
        }
    }

    return {};
}

ReferenceSearchResult ClangNavigator::find_all_references(
    const std::string& current_file,
    int line,
    int column,
    const std::string& file_content,
    const std::vector<std::pair<std::string, std::string>>& open_buffers
) {
    ReferenceSearchResult result;
    std::string abs_current = std::filesystem::absolute(current_file).string();
    CXTranslationUnit tu = get_or_create_translation_unit(abs_current, file_content);
    if (!tu) {
        return result;
    }

    CXFile file = clang_getFile(tu, abs_current.c_str());
    if (!file) {
        return result;
    }

    CXSourceLocation loc = clang_getLocation(tu, file, line, column);
    CXCursor cursor = clang_getCursor(tu, loc);

    if (clang_Cursor_isNull(cursor)) {
        return result;
    }

    CXCursor referenced = clang_getCursorReferenced(cursor);
    CXCursor target = clang_Cursor_isNull(referenced) ? cursor : referenced;

    std::string usr = cx_to_string_disposed(clang_getCursorUSR(target));
    if (usr.empty()) {
        usr = cx_to_string_disposed(clang_getCursorUSR(cursor));
    }

    std::string symbol_name = cx_to_string_disposed(clang_getCursorSpelling(target));
    if (symbol_name.empty()) {
        symbol_name = cx_to_string_disposed(clang_getCursorSpelling(cursor));
    }

    result.symbol_name = symbol_name;
    result.usr = usr;

    if (!usr.empty()) {
        result.references = m_ref_store.get_references(usr);
    }

    if (result.references.empty() && !symbol_name.empty()) {
        result.references = m_ref_store.find_references_by_name(symbol_name);
    }

    if (!result.references.empty()) {
        std::sort(result.references.begin(), result.references.end(), [](const ReferenceItem& a, const ReferenceItem& b) {
            if (a.file_path != b.file_path) return a.file_path < b.file_path;
            if (a.line != b.line) return a.line < b.line;
            return a.column < b.column;
        });
        return result;
    }

    auto classify_ref_kind = [](CXCursor c, CXCursor parent) -> ReferenceKind {
        CXCursorKind kind = clang_getCursorKind(c);
        if (clang_isDeclaration(kind)) {
            if (clang_isCursorDefinition(c)) {
                return ReferenceKind::Definition;
            }
            return ReferenceKind::Declaration;
        } else if (kind == CXCursor_CallExpr || kind == CXCursor_MemberRefExpr ||
                   kind == CXCursor_CXXMethod || kind == CXCursor_Constructor) {
            return ReferenceKind::Call;
        } else if (clang_isReference(kind) || kind == CXCursor_TypeRef || kind == CXCursor_TemplateRef ||
                   kind == CXCursor_NamespaceRef) {
            return ReferenceKind::TypeRef;
        } else if (kind == CXCursor_DeclRefExpr) {
            CXCursorKind parent_kind = clang_getCursorKind(parent);
            if (parent_kind == CXCursor_UnaryOperator || parent_kind == CXCursor_CompoundAssignOperator) {
                return ReferenceKind::Write;
            }
            return ReferenceKind::Read;
        }
        return ReferenceKind::Other;
    };

    auto scan_tu_for_symbol = [&](CXTranslationUnit scan_tu, const std::string& scan_file_path, const std::string& scan_content) {
        std::vector<std::string> lines;
        std::istringstream stream(scan_content);
        std::string l;
        while (std::getline(stream, l)) {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            lines.push_back(l);
        }

        struct FallbackContext {
            std::string scan_file;
            std::string target_usr;
            std::string target_name;
            CXCursor target_cursor;
            const std::vector<std::string>* lines_ptr;
            decltype(classify_ref_kind)* classifier;
            ClangNavigator* navigator;
            std::vector<ReferenceItem> items;
        } ctx;

        ctx.scan_file = scan_file_path;
        ctx.target_usr = usr;
        ctx.target_name = symbol_name;
        ctx.target_cursor = target;
        ctx.lines_ptr = &lines;
        ctx.classifier = &classify_ref_kind;
        ctx.navigator = this;

        clang_visitChildren(
            clang_getTranslationUnitCursor(scan_tu),
            [](CXCursor c, CXCursor parent, CXClientData client_data) -> CXChildVisitResult {
                auto* ctxt = static_cast<FallbackContext*>(client_data);

                CXSourceLocation cloc = clang_getCursorLocation(c);
                CXFile cfile;
                unsigned int line_num = 0, col_num = 0;
                clang_getSpellingLocation(cloc, &cfile, &line_num, &col_num, nullptr);
                if (!cfile) return CXChildVisit_Continue;

                std::string current_cursor_file = cx_to_string_disposed(clang_getFileName(cfile));
                if (current_cursor_file != ctxt->scan_file) {
                    return CXChildVisit_Continue;
                }

                CXCursor c_referenced = clang_getCursorReferenced(c);
                CXCursor c_target = clang_Cursor_isNull(c_referenced) ? c : c_referenced;

                bool matches = false;
                std::string c_usr = cx_to_string_disposed(clang_getCursorUSR(c_target));
                if (!ctxt->target_usr.empty() && c_usr == ctxt->target_usr) {
                    matches = true;
                } else if (clang_equalCursors(c_target, ctxt->target_cursor)) {
                    matches = true;
                } else if (clang_equalCursors(c, ctxt->target_cursor)) {
                    matches = true;
                } else if (ctxt->target_usr.empty() && !ctxt->target_name.empty()) {
                    std::string c_spelling = cx_to_string_disposed(clang_getCursorSpelling(c));
                    if (c_spelling == ctxt->target_name) {
                        matches = true;
                    }
                }

                if (matches) {
                    ReferenceItem item;
                    item.file_path = ctxt->scan_file;
                    item.line = static_cast<int>(line_num);
                    item.column = static_cast<int>(col_num);
                    item.kind = (*ctxt->classifier)(c, parent);
                    item.symbol_name = ctxt->target_name;

                    if (ctxt->lines_ptr && line_num > 0 && line_num <= ctxt->lines_ptr->size()) {
                        std::string preview = (*ctxt->lines_ptr)[line_num - 1];
                        size_t start = preview.find_first_not_of(" \t");
                        if (start != std::string::npos) preview = preview.substr(start);
                        if (preview.size() > 140) preview = preview.substr(0, 140) + "...";
                        item.line_preview = preview;
                    } else {
                        item.line_preview = ctxt->navigator->extract_line_preview(ctxt->scan_file, line_num);
                    }

                    ctxt->items.push_back(item);
                }

                return CXChildVisit_Recurse;
            },
            &ctx
        );

        return ctx.items;
    };

    auto current_items = scan_tu_for_symbol(tu, abs_current, file_content);
    result.references.insert(result.references.end(), current_items.begin(), current_items.end());

    if (!open_buffers.empty()) {
        unsigned int num_workers = get_optimal_thread_count();
        num_workers = std::min(num_workers, static_cast<unsigned int>(open_buffers.size()));

        if (num_workers <= 1) {
            for (const auto& [buf_path, buf_content] : open_buffers) {
                std::string abs_buf_path = std::filesystem::absolute(buf_path).string();
                if (abs_buf_path == abs_current) continue;

                CXTranslationUnit other_tu = get_or_create_translation_unit(abs_buf_path, buf_content);
                if (other_tu) {
                    auto other_items = scan_tu_for_symbol(other_tu, abs_buf_path, buf_content);
                    result.references.insert(result.references.end(), other_items.begin(), other_items.end());
                }
            }
        } else {
            std::vector<std::vector<ReferenceItem>> parallel_results(open_buffers.size());
            std::atomic<size_t> next_buf_idx{0};
            std::vector<std::thread> search_threads;
            search_threads.reserve(num_workers);

            for (unsigned int w = 0; w < num_workers; ++w) {
                search_threads.emplace_back([this, &open_buffers, &abs_current, &next_buf_idx, &parallel_results, &scan_tu_for_symbol]() {
                    while (true) {
                        size_t b_idx = next_buf_idx.fetch_add(1);
                        if (b_idx >= open_buffers.size()) break;

                        const auto& [buf_path, buf_content] = open_buffers[b_idx];
                        std::string abs_buf_path = std::filesystem::absolute(buf_path).string();
                        if (abs_buf_path == abs_current) continue;

                        CXTranslationUnit other_tu = get_or_create_translation_unit(abs_buf_path, buf_content);
                        if (other_tu) {
                            parallel_results[b_idx] = scan_tu_for_symbol(other_tu, abs_buf_path, buf_content);
                        }
                    }
                });
            }

            for (auto& st : search_threads) {
                if (st.joinable()) {
                    st.join();
                }
            }

            for (auto& items : parallel_results) {
                result.references.insert(result.references.end(),
                                         std::make_move_iterator(items.begin()),
                                         std::make_move_iterator(items.end()));
            }
        }
    }

    std::sort(result.references.begin(), result.references.end(), [](const ReferenceItem& a, const ReferenceItem& b) {
        if (a.file_path != b.file_path) return a.file_path < b.file_path;
        if (a.line != b.line) return a.line < b.line;
        return a.column < b.column;
    });

    result.references.erase(
        std::unique(result.references.begin(), result.references.end(), [](const ReferenceItem& a, const ReferenceItem& b) {
            return a.file_path == b.file_path && a.line == b.line && a.column == b.column;
        }),
        result.references.end()
    );

    return result;
}
