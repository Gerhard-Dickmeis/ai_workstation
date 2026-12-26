#Part 1: Portable Umstellung Dateipfade

Hier ist die detaillierte Lokalisierung aller kritischen Stellen im bestehenden Code sowie der darauf
abgestimmte Architektur- und Migrationsplan zur vollständigen Plattformunabhängigkeit (Linux/Windows).

---

### Teil 1: Lokalisierung aller kritischen Stellen

Die kritischen Stellen lassen sich in vier Kategorien einteilen:
1. **Manuelle String-Konkatenation mit `"/"`** (Gefahr inkonsistenter Pfade)
2. **Plattformabhängige String-Prüfungen (`find("/...")`) und Pfad-Parsing**
3. **Plattformspezifische Pfade (z. B. `/tmp/...`, `~/.config/...`)**
4. **Shell-Kommandos und systemnahe Aufrufe (`mkdir -p`, POSIX-Befehle)**

---

#### 1. Manuelle String-Zusammensetzung mit `"/"`
* **`src/core/AgentExecutor.cpp`**:
  * **Zeile 417–419 (`saveLog`)**:
    ```cpp
    std::string logDir = projectDir_ + "/logs";
    std::string filepath = logDir + "/" + logFileName;
    ```
    *Problem:* Direkte String-Verkettung mit `"/"`.
  * **Zeile 486 (`saveProjectFile`)**:
    ```cpp
    std::string fullPath = projectDir_ + "/" + relativePath;
    ```
    *Problem:* Direkte String-Verkettung.

* **`src/core/Orchestrator.cpp`**:
  * **Zeile 251–257 (`runManager`)**:
    ```cpp
    std::string altPath = projectDir_ + "/" + taskOrFile;
    std::string docPath = projectDir_ + "/docs/" + taskOrFile;
    ```
  * **Zeile 291–294 (`runAutonomyLoop`)**:
    ```cpp
    std::string taskFile = projectDir_ + "/" + config_.get("Commands", "ArtTask", "docs/newtask.txt");
    std::string taskDesc = readFile(projectDir_ + "/docs/task.txt");
    ```
  * **Zeile 567 (`runFromCli`)**:
    ```cpp
    std::string altPath = projectDir_ + "/" + reqFile;
    ```

* **`src/gui/FileExplorer.cpp`**:
  * **Zeile 707 (`setup_recursive_monitor`)**:
    ```cpp
    setup_recursive_monitor(directory_path + "/" + name);
    ```
    *Problem:* Hardcodierter Slash im Rekursionsaufruf.

---

#### 2. Fehlerhafte Annahmen über Trennzeichen & Pfad-Schnittoperationen
* **`src/core/AgentExecutor.cpp`**:
  * **Zeile 487–492 (`saveProjectFile`)**:
    ```cpp
    size_t lastSlash = fullPath.find_last_of('/');
    if (lastSlash != std::string::npos) {
        std::string dirPath = fullPath.substr(0, lastSlash);
        std::string cmd = "mkdir -p \"" + dirPath + "\"";
        std::system(cmd.c_str());
    }
    ```
    *Sehr kritisch:* 
    1. Sucht ausschließlich nach `/`. Unter Windows mit `\` liefert `find_last_of('/')` `npos` oder scheidet falsch ab.
    2. Führt `mkdir -p` aus, was unter Windows (`cmd.exe` / `powershell`) fehlschlägt! C++17 bietet hierfür `std::filesystem::create_directories()`.

* **`src/core/FileExtractor.cpp`**:
  * **Zeile 53 (`isPlaceholderOrInvalidPath`)**:
    ```cpp
    if (c == '"' || c == '\'' || c == '<' || c == '>' || c == '*' || c == '?' || c == '|' || c == '\\') {
        return true;
    }
    ```
    *Sehr kritisch:* Backslash `\\` wird hier explizit als **ungültiges Zeichen** deklariert! Sobald unter Windows Pfade wie `src\gui\View.cpp` auftauchen, verwirft der `FileExtractor` die Datei vollständig als ungültigen Platzhalter.

* **`src/gui/ClangNavigator.cpp`**:
  * **Zeile 524–533 (`resolve_source_file`)**:
    ```cpp
    std::string path_str = p.string();
    size_t inc_pos = path_str.find("/include/");
    if (inc_pos != std::string::npos) {
        std::string src_path_str = path_str;
        src_path_str.replace(inc_pos, 9, "/src/");
        // ...
    ```
    *Kritisch:* Sucht exakt nach `"/include/"` und ersetzt mit `"/src/"`. Unter Windows mit nativen Trennzeichen (`\include\`) schlägt die Header-zu-Source-Auflösung fehl.

* **`src/gui/ChatView.cpp`**:
  * **Zeile 670–674 (`send_message_async`)**:
    ```cpp
    if (!activeFilepath.empty() && (activeFilepath[0] == '/' || activeFilepath[0] == '\\')) {
        activeFilepath = activeFilepath.substr(1);
    }
    ```
    (Hier wurde bereits an beide Separatoren gedacht – sollte aber einheitlich über `lexically_normal()` / `relative()` gelöst sein).

---

#### 3. Hardcodierte POSIX-Verzeichnisse (`/tmp`, `$HOME/.config`)
* **`src/gui/EditorView.cpp`**:
  * **Zeile 470 (`preview_document`)**:
    ```cpp
    std::string preview_path = "/tmp/ai_workstation_preview.pdf";
    ```
    *Kritisch:* Unter Windows existiert `/tmp` nicht. Muss `std::filesystem::temp_directory_path()` verwenden.

* **`src/voice/VoiceEngine.cpp`**:
  * **Zeile 48 (`Impl::temp_wav_path`)**:
    ```cpp
    std::string temp_wav_path = "/tmp/ai_workstation_rec.wav";
    ```
    *Kritisch:* Ebenfalls hardcodierter `/tmp/`-Pfad.

* **`src/ConfigManager.cpp`**:
  * **Zeile 60–71 (`getConfigDir`)**:
    Liest nur `std::getenv("HOME")` und hängt `.config/ai_workstation` an.
    *Portabilität:* Unter Windows sollte `%APPDATA%` oder `%USERPROFILE%` geprüft werden, falls `HOME` nicht gesetzt ist.

---

#### 4. Vordefinierte Artefakt- und Kommando-Defaults in Konfigurationsdateien
* In `MainWindow.cpp`, `SettingsDialog.cpp`, `WorkflowDialog.cpp`, `ProjectManager.cpp` und `Orchestrator.cpp`:
  * Default-Strings wie `"docs/requirements.txt"`, `"docs/manager_concept.md"`, `"docs/newtask.txt"`.
  * *Hinweis:* Bei Übergabe an `std::filesystem::path` werden Forward-Slashes auf Windows intern akzeptiert, sollten jedoch bei der Ausgabe und String-Operationen normalisiert werden (`path.make_preferred()` bzw. `lexically_normal()`).

---

### Teil 2: Umbau- und Migrationsplan

Der Umbau erfolgt in vier sauberen Schritten ohne Greenfield-Neuerfindungen:

```
┌────────────────────────────────────────────────────────────────────────┐
│ Phase 1: Bereinigung der Inkompatibilitäten (FileExtractor & Agent)   │
│          - '\\' in FileExtractor erlauben                              │
│          - 'mkdir -p' durch std::filesystem::create_directories ersetzen │
└───────────────────────────────────┬────────────────────────────────────┘
                                    │
┌───────────────────────────────────▼────────────────────────────────────┐
│ Phase 2: String-Konkatenationen auf std::filesystem::path umstellen    │
│          - projectDir_ + "/" + ... durch path(projectDir_) / ...        │
│          - Verzeichnis-Rekursionen auf operator/ migrieren             │
└───────────────────────────────────┬────────────────────────────────────┘
                                    │
┌───────────────────────────────────▼────────────────────────────────────┐
│ Phase 3: Pfad-Logik & Algorithmen anpassen                            │
│          - ClangNavigator: Trennzeichenunabhängige Pfadanalyse         │
│          - Temp-Verzeichnisse: std::filesystem::temp_directory_path() │
└───────────────────────────────────┬────────────────────────────────────┘
                                    │
┌───────────────────────────────────▼────────────────────────────────────┐
│ Phase 4: Konfigurations- & Systempfade portabel kapseln                │
│          - ConfigManager: Windows APPDATA / Linux HOME Kapselung       │
│          - Build-Validierung auf Linux und Vorbereitung Windows        │
└────────────────────────────────────────────────────────────────────────┘
```

#### Detaillierte Etappen:

1. **Etappe 1: Behebung des Blockers in `FileExtractor` & `AgentExecutor`**
   * In `src/core/FileExtractor.cpp`: Den Check `c == '\\'` in `isPlaceholderOrInvalidPath()` entfernen, damit legitime Windows-Pfade nicht verworfen werden.
   * In `src/core/AgentExecutor.cpp`: In `saveProjectFile()` die manuelle String-Suche `find_last_of('/')` und den Systembefehl `mkdir -p` komplett ersetzen durch:
     ```cpp
     std::filesystem::path fullPath = std::filesystem::path(projectDir_) / relativePath;
     std::error_code ec;
     std::filesystem::create_directories(fullPath.parent_path(), ec);
     ```

2. **Etappe 2: Konsequente Umstellung von `+ "/"` auf `std::filesystem::path::operator/`**
   * `src/core/AgentExecutor.cpp`: `logDir` und `filepath` in `saveLog()` via `std::filesystem::path` kombinieren.
   * `src/core/Orchestrator.cpp`: Alle Stellen mit `projectDir_ + "/" + ...` und `projectDir_ + "/docs/" + ...` auf `std::filesystem::path(projectDir_) / ...` umstellen.
   * `src/gui/FileExplorer.cpp`: In `setup_recursive_monitor()` die Zeile `directory_path + "/" + name` ersetzen durch `(std::filesystem::path(directory_path) / name).string()`.

3. **Etappe 3: Pfad-Ersetzungen und temporäre Pfade**
   * `src/gui/ClangNavigator.cpp`: In `resolve_source_file()` nicht mehr starr nach `"/include/"` suchen, sondern Pfadkomponenten iterieren oder sowohl `"/include/"` als auch `"\\include\\"` unterstützen.
   * `src/gui/EditorView.cpp` & `src/voice/VoiceEngine.cpp`: Temporäre Dateien über `std::filesystem::temp_directory_path() / "ai_workstation_preview.pdf"` bzw. `temp_wav_path` auflösen.

4. **Etappe 4: Konfigurationsordner in `ConfigManager` portabel machen**
   * In `src/ConfigManager.cpp`: Neben `HOME` unter Windows auch `APPDATA` bzw. `USERPROFILE` abfragen:
     ```cpp
     #ifdef _WIN32
     const char* appdata = std::getenv("APPDATA");
     // Fallback auf USERPROFILE
     #else
     const char* home = std::getenv("HOME");
     #endif
     ```
     
#Phase 2: Umstellung der restlichen Software:

Hier ist die detaillierte Analyse aller kritischen Stellen im aktuellen Code sowie der
strukturierte Plan für die Portierung auf Windows (unter Beibehaltung von Linux als Entwicklungs- und Cross-Compile-Umgebung).

---

# Teil 1: Lokalisierung aller kritischen Stellen

### 1. POSIX-Prozessverwaltung, Pipes und `<sys/wait.h>`
Unter Windows existiert `<sys/wait.h>` nicht (bzw. ist unter MinGW-w64 unvollständig). Zudem verhält sich `pclose()` unter Windows fundamental anders als unter Linux (kein Makro-Decoding wie `WIFEXITED`/`WEXITSTATUS`, sondern der Exit-Code wird direkt zurückgegeben).
* **`src/core/AgentExecutor.cpp`** (Z. 37, Z. 503–515):
  * `#include <sys/wait.h>`
  * `WIFEXITED(pcloseStatus)` und `WEXITSTATUS(pcloseStatus)` bei `executeBuildWithCapture()`
  * Aufruf von `popen("cd ... && (...) 2>&1", "r")` (POSIX-Shell-Syntax `&&`, `()`, `2>&1` in `cmd.exe` nicht 1:1 portabel).
* **`src/core/GitController.cpp`** (Z. 31, Z. 94–103):
  * `#include <sys/wait.h>`
  * `WIFEXITED(pcloseStatus)` und `WEXITSTATUS(pcloseStatus)` bei `executeCommand()`.
* **`src/core/WorkflowController.cpp`** (Z. 182–184):
  * `Gio::Subprocess::create({"sh", "-c", resolvedCmd})`: Auf einem Standard-Windows existiert `sh` nicht. Hier wird `cmd.exe /c` oder ein direkter Aufruf benötigt.

---

### 2. POSIX-Shell-Aufrufe, Terminal-Starter und Shell-Argument-Maskierung
* **`src/core/WorkflowController.cpp`**:
  * **Z. 22–34 (`escapeShellArg`)**: Maskiert mit einfachen Anführungszeichen `'arg'`. Windows (`cmd.exe`) versteht keine einfachen Anführungszeichen, sondern benötigt doppelte Anführungszeichen `"` mit spezifischem Escaping (`^` bzw. `""`).
  * **Z. 256–280 (`runInTerminal`)**: Sucht nach Linux-Terminals (`ptyxis`, `gnome-terminal`, `konsole`, `alacritty`, `xterm`) und baut ein Bash-Kommando (`-- bash -c "...; read"`). Auf Windows muss `cmd.exe /k`, `powershell.exe` oder `wt.exe` (Windows Terminal) gestartet werden.
  * **Z. 286 (`runShell`)**: Startet hartkodiert `"bash"`. Auf Windows: `cmd.exe` oder `powershell.exe`.
  * **Z. 248 (`runWorkflowAgent`)**: `resolvedCmd + " &"` nutzt das Unix-Job-Control-Zeichen `&` für Hintergrundprozesse. Unter Windows führt dies zu Syntaxfehlern oder unerwünschtem Verhalten (dort `start "" ...`).
* **`src/core/AgentExecutor.cpp`** (Z. 396–402):
  * `std::system("which wkhtmltopdf >/dev/null 2>&1")`: `which` und `>/dev/null` existieren auf Windows nicht (dort `where` oder platformunabhängig `Glib::find_program_in_path()`, Umleitung `>NUL`).
  * `std::system(cmd.c_str())` mit `mkdir -p`: Unix-Kommando `mkdir -p` schlägt in `cmd.exe` fehl. (Hier sollte ohnehin `std::filesystem::create_directories()` genutzt werden).
* **`src/gui/ChatView.cpp`** (Z. 651):
  * `popen("pdftotext -layout ... - 2>/dev/null", "r")`: Pipe-Syntax und `2>/dev/null` ist POSIX-spezifisch.

---

### 3. Externe Dokumenten- und Vorschauanzeige (`xdg-open`)
* **`src/gui/MainWindow.cpp`** (Z. 562–564):
  * `std::string cmd = "xdg-open \"" + filepath + "\" &"; std::system(cmd.c_str());`
* **`src/gui/EditorView.cpp`** (Z. 560–562):
  * `std::string cmd = "xdg-open \"" + preview_path + "\" &"; (void)std::system(cmd.c_str());`
  * `xdg-open` ist rein Linux-spezifisch. Unter Windows muss `ShellExecuteA(..., "open", ...)` oder GLibs `g_app_info_launch_default_for_uri()` verwendet werden.

---

### 4. Audio-Subsystem (ALSA-Kopplung)
Das Sprachsystem ist gegenwärtig komplett auf ALSA ausgelegt:
* **`src/voice/VoiceEngine.cpp`**:
  * Z. 129: `arecord -f S16_LE -c 1 -r 16000 -t wav /tmp/... 2>/dev/null` (Aufnahme über ALSA-CLI).
  * Z. 195: `pkill arecord 2>/dev/null` (Prozessabschuss über Linux-Tools).
  * Z. 242–245: `echo '...' | piper ... | aplay -D ...` (Wiedergabe über ALSA-CLI).
  * Z. 256: `pkill piper 2>/dev/null`.
* **`src/gui/dialogs/AudioDeviceDialog.cpp`**:
  * Z. 27–60: Liest Geräte via `popen("aplay -l 2>/dev/null", "r")` und parst ALSA-Kartenbezeichnungen ("Karte/card ... Gerät/device").
  * Dialog erwartet ALSA-Identifier wie `plughw:0,0` oder `default`.
* Unter Windows existiert weder ALSA noch `aplay`/`arecord`. Hier wird entweder WASAPI / WaveIn/WaveOut, ein plattformunabhängiger Header wie `miniaudio.h` (empfohlen, Header-only C/C++) oder PortAudio benötigt.

---

### 5. Umgebungsvariablen, Lokalisierung (i18n) und Temporärverzeichnisse
* **`src/ConfigManager.cpp`** (Z. 68–77):
  * `std::getenv("HOME")` ist auf Windows oft ungesetzt (Windows nutzt `%APPDATA%` oder `%USERPROFILE%`).
  * Pfad `~/.config/ai_workstation` ist XDG-spezifisch (auf Windows: `%APPDATA%/ai_workstation`).
* **`src/core/I18nManager.cpp`**:
  * Z. 48–60: `setenv("LANGUAGE", ...)` und `setenv("LC_ALL", ...)` – `setenv()` ist eine POSIX-Funktion und existiert im MSVC/MinGW C-Runtime-Header `<cstdlib>` nicht (dort `_putenv()` bzw. `_putenv_s()`).
  * Z. 20–32: Hartkodierte Unix-Pfade `/usr/share/locale` und `/usr/local/share/locale`.
  * Z. 65: `setlocale(LC_ALL, "C.UTF-8")` – "C.UTF-8" wird von der Windows-CRT traditionell nicht unterstützt (Windows nutzt `".UTF-8"`).
* **Hartkodierte `/tmp/`-Dateipfade**:
  * `src/gui/EditorView.cpp` (Z. 498): `"/tmp/ai_workstation_preview.pdf"`
  * `src/voice/VoiceEngine.cpp` (Z. 47): `"/tmp/ai_workstation_rec.wav"`
  * Unter Windows existiert kein `/tmp/`. Notwendig: `std::filesystem::temp_directory_path()`.

---

### 6. Signalbehandlung
* **`src/core/Orchestrator.cpp`** (Z. 42, Z. 375–376):
  * `std::signal(SIGINT, signalHandler);`
  * `std::signal(SIGTERM, signalHandler);`
  * `SIGTERM` wird unter Windows für GUI/Konsolen-Prozesse anders bzw. gar nicht via `raise`/Signal ausgelöst; für Konsole empfiehlt sich unter Windows `SetConsoleCtrlHandler`.

---

### 7. ClangNavigator: Compiler-Flags und Include-Pfade
* **`src/gui/ClangNavigator.cpp`** (Z. 637–671):
  * `popen("clang -print-resource-dir 2>/dev/null", "r")`
  * `popen("pkg-config --cflags gtkmm-4.0 gtksourceview-5 libcurl 2>/dev/null", "r")`
  * Auf Windows muss sichergestellt sein, dass Clang die Resource-Dirs und Standard-Header (MinGW bzw. MSVC-Header) auflösen kann, da `pkg-config` nicht immer im Runtime-PATH liegt.

---

### 8. Build-System & Third-Party-Bibliotheken (Makefile & Linker)
* **`Makefile`**:
  * ELF-spezifische Linker-Flags:
    * `-Wl,-rpath,'$$ORIGIN/../lib'` (PE/COFF unter Windows kennt kein RPATH; DLLs müssen im selben Verzeichnis wie die `.exe` oder im `PATH` liegen).
    * `-Wl,--disable-new-dtags`.
  * Bibliotheken:
    * `-lpthread` (unter MinGW: `-lwinpthread` oder `-lpthread` je nach Toolchain).
    * `-ldl` existiert unter Windows nicht (Dynamisches Laden erfolgt via `LoadLibrary`/`GetProcAddress` bzw. GLib `g_module`).
    * Fehlende Windows-Libs: `-lws2_32` (für `libcurl` Winsock-Sockets), `-lshlwapi`, `-lole32`.
  * Binaries und Shared Libraries:
    * `ai_workstation` -> muss `ai_workstation.exe` werden.
    * `piper` und `onnxruntime`: aktuell liegen `.so`-Dateien in `lib/`. Unter Windows werden `.dll`-Dateien benötigt.

---

# Teil 2: Plan zum Umbau des Systems

Da die **Entwicklungsumgebung Linux bleibt**, ist die Zielarchitektur ein **Cross-Compiling-Setup von Linux nach Windows (MinGW-w64)**.

```
+-------------------------------------------------------------+
|               Linux Host (Entwicklungsumgebung)             |
|  - Editor / IDE unter Linux                                 |
|  - Cross-Compiler: x86_64-w64-mingw32-g++                  |
|  - Target: Windows x86_64 PE Binary (.exe + .dll)           |
+-------------------------------------------------------------+
                              |
                              v
+-------------------------------------------------------------+
|             Plattform-Abstraktions-Layer (PAL)              |
|  [OSPlatform]     [ProcessRunner]      [AudioBackend]       |
|  Linux: POSIX     Linux: fork/pipe     Linux: ALSA          |
|  Win: Win32 API   Win: CreateProcess   Win: Miniaudio/WASAPI|
+-------------------------------------------------------------+
```

---

### Etappe 1: Plattform-Hilfsmodul (`core/PlatformUtils.h/.cpp`) einführen
Ziel: Kapselung aller OS-spezifischen Basisoperationen an einer zentralen Stelle, statt `#ifdef _WIN32` quer im Code zu verteilen.
1. **Umgebungsvariablen**:
   * Ersatz für `setenv()`: `PlatformUtils::setEnv(key, val)` (`setenv` auf Linux, `_putenv_s` auf Windows).
   * Ermittlung des User-Home/Config-Pfads: `PlatformUtils::getConfigDir()` (nutzt `%APPDATA%` auf Windows, `$HOME/.config` auf Linux).
2. **Temporäre Pfade**:
   * `PlatformUtils::getTempFilePath(filename)` basierend auf `std::filesystem::temp_directory_path()`.
3. **Dokumenten- und Datei-Starter**:
   * `PlatformUtils::openInDefaultViewer(path)`: nutzt `xdg-open` unter Linux, `ShellExecuteA(NULL, "open", ...)` unter Windows (oder universell `g_app_info_launch_default_for_uri`).

---

### Etappe 2: Prozess- und Befehlsausführung vereinheitlichen (`core/ProcessRunner`)
Ziel: Beseitigung von `<sys/wait.h>` und inkonsistenten `popen()` / `system()`-Konstrukten.
1. **Rückgabewert-Ermittlung**:
   * Abstrahieren des `pclose()`-Verhaltens:
     ```cpp
     #ifdef _WIN32
         return pcloseStatus; // Auf Windows direkt der Exitcode
     #else
         return WIFEXITED(pcloseStatus) ? WEXITSTATUS(pcloseStatus) : -1;
     #endif
     ```
2. **Terminal-Starter (`WorkflowController`)**:
   * Windows-Zweig für `runInTerminal()`: Starten von `cmd.exe /c start "AI Workstation Task" cmd.exe /k "..."` oder `powershell.exe -NoExit -Command "..."`.
   * Argument-Escaping: Windows-konformes Quoting (`"` statt `'`).
3. **Dateisystem-Befehle bereinigen**:
   * Ersetzen aller `std::system("mkdir -p ...")` durch das standardkonforme `std::filesystem::create_directories()`.
   * Ersetzen von `std::system("which ...")` durch `Glib::find_program_in_path()`.

---

### Etappe 3: Audio-Subsystem entkoppeln & portieren
Ziel: Ersetzen der Linux-CLI-Aufrufe (`arecord`, `aplay`, `pkill`) durch eine native oder universelle Audioschnittstelle.
1. **Audio-Backend abstrahieren**:
   * Integration einer schlanken C/C++ Header-Only-Bibliothek (z. B. `miniaudio.h`):
     * Unterstützt nativ ALSA / PulseAudio unter Linux **und** WASAPI / DirectSound unter Windows ohne externe Binaries (`aplay`/`arecord`).
     * Ermöglicht saubere Geräteabfrage (Gerätenamen für Dropdown-Dialog auf beiden Betriebssystemen ohne Text-Parsing von CLI-Ausgaben).
2. **TTS / Piper Integration**:
   * Ersetzen der Shell-Pipe (`echo | piper | aplay`) durch In-Process Audio-Streaming oder WAV-Generierung gefolgt von Miniaudio-Playback.
   * Bereitstellung von Piper/ONNX-Runtime als Windows-DLLs (`piper_phonemize.dll`, `onnxruntime.dll`).

---

### Etappe 4: Internationalisierung (i18n) & String-Encoding
1. **Locale-Initialisierung**:
   * Bereitstellung einer Windows-kompatiblen Locale-Initialisierung in `I18nManager.cpp` (`.UTF-8` anstelle von `C.UTF-8`).
   * Fallback-Pfad für gettext-Dateien (`.mo`) relativ zur `.exe` (z. B. `<exe_dir>/locale/`).

---

### Etappe 5: Build-System & Cross-Compilation (Linux Host -> Windows Target)
1. **Cross-Compiler Toolchain**:
   * Einsatz von `x86_64-w64-mingw32-g++`.
   * Cross-`pkg-config` für Windows-Libraries (GTK4, GtkSourceView5, libcurl).
2. **Linker- und Flag-Anpassungen im Makefile**:
   * Unterscheidung nach `TARGET_OS ?= linux` vs `TARGET_OS = windows`.
   * Entfernen von `-Wl,-rpath` und `-ldl` bei Windows-Build.
   * Hinzufügen von `-lws2_32 -lole32 -lshell32` für Windows.
   * Zieldatei: `$(BIN_DIR)/ai_workstation.exe`.
3. **DLL-Deployment**:
   * Bereitstellen eines Skripts, das die erforderlichen MinGW-DLLs (GTK4-Stack, Libclang, Curl) und Third-Party-DLLs neben die `.exe` in den `bin/`-Ordner kopiert, sodass das Windows-Paket autark lauffähig ist.

---



