# AI Workstation

Eine C++-Anwendung / Workstation zur Steuerung und Orchestrierung von lokalen und Cloud-basierten KI-Modellen (z. B. Llama, Gemini).

## Vorwort

Ich habe das Projekt angefangen, weil ich neugierig auf die Möglichkeiten der Verwendung von KI in der Softwareentwicklung war und bin.
Nach einer anfänglich rein Kommandozeilen basierten Anwendung wollte ich darum herum eine GUI aufbauen, was dann deutlich eskaliert ist. 🤭

Nachdem ein gewisses Grundsystem vorhanden war, habe ich die ai_workstation auch benutzt um diese zu erweitern. Mit der Workstation
kommt man jetzt sehr nahe an den Gedanken der Aspekt orientierten Softwareentwicklung der 70er/80er Jahre heran, nur auf einem ganz anderem Level.

Da ich jetzt nicht mehr im Arbeitsprozess bin, habe ich das Projekt aus reiner Neugier und Lust auf Neues angefangen.
Glücklicherweise steht da jetzt kein Zeit- und Budgetdruck mehr hinter und man kann seiner Kreativität seinen freien Lauf lassen.

Es würde mich sehr freuen, wenn das Projekt in der Community Anklang findet und entweder als Thinktank oder in der Produktion eingesetzt würde.
Dazu wünsche ich allen KI Enthusiasten viel Spass und Erfolg mit der ai_workstation.

Ach ja:
Dieses Projekt ist aus meiner langjährigen IT-Praxis entstanden und wird von mir in meiner Freizeit gepflegt.
Konstruktiver Austausch ist willkommen – bitte habt aber Verständnis, dass ich hier keinen regulären Support leisten kann.

## Funktionen

- **Multi-Modell-Support:** Unterstützung für lokale Instanzen (wie Ollama/Llama) und externe APIs.
- **Workspace-Verwaltung:** Flexible Ausführung von Aufgaben und Requests innerhalb definierter Projektverzeichnisse.
- **GUI-Steuerung:** Grafische Benutzeroberfläche für die einfache und übersichtliche Bedienung.

## Voraussetzungen

Das System ist auf einem Fedora 45 Rechner erstellt worden.
Eine Portierung auf andere Betriebssysteme als Linux ist momentan nicht vorgesehen.

Obwohl: Siehe unten bei Aussichten. Vielleicht hat ja jemand Interesse...

- C++ Compiler (z. B. `g++` oder `clang++`)
- `make`
- Optional: [Doxygen](https://doxygen.nl) zur Generierung der Code-Dokumentation
- Optional: Lokal laufender Llama-/Ollama-Server (Standard: `http://localhost:11434/v1`)
- Optional: Zur Nutzung von GEMINI wird ein API-Key benötigt. Dieser muss als Umgebungsvariable in der `~/.bashrc` hinterlegt werden:
  ```bash
  export GEMINI_API_KEY="dein-api-key"
  ```

## Installation & Kompilieren

Wichtig: Es müssen noch diverse Entwicklungsmodule vorhanden sein.

   ```bash
   sudo dnf install gtkmm4.0-devel gtksourceview5-devel libcurl-devel clang-devel nlohmann-json-devel rpmbuild
   ```
   Das installiert notwendige Module, die zum Compilieren erforderlich sind.

1. Repository klonen:
   ```bash
   git clone https://github.com/Gerhard-Dickmeis/ai_workstation.git
   cd ai_workstation
   ```

2. Projekt mit `make` bauen:
   ```bash
   make
   ```
   
3. Wer eine funktionierende Konfiguration sucht,
   dem empfehle ich sich die Dateien im config Ordner direkt nach ~/username/.config/ai_workstation zu kopieren.
   Ich habe im Repository im Folder config eine funktionierende Konfiguration hinterlegt, die ich auch für die Arbeit mit der Workstation
   verwende. Das ist insbesondere hilfreich wenn es um die Einstellungen des eingebauten KI-Orchestrator geht.
   Die Workstation baut diese Dateien beim ersten Start selber auf, aber es kann sein das die generierte Konfiguration
   leicht abweicht, speziell bei den Rollen könnte je nach verwendeter KI Anpassungsbedarf sein.
   Aber bitte Punkt 4 beachten, wenn die Sprachsynthese genutzt werden soll!

   ```bash
   cd [pfad der heruntergeladenen sourcen]/config
   cp -rf * ~/.config/ai_workstation
   ```
   
4. Wer die Sprachaus- und eingabe benutzen möchte, dem empfehle ich sich bei GitHub das Repository von piper und whisper.cpp anzusehen.
   dort findet man passende Sprachmodelle.
   
   👉 Als Tipp:
   Haupt-Repository (Code, Installation & Dokumentation):[https://github.com/rhasspy/piper](https://github.com/rhasspy/piper)
   Stimmpakete & ONNX-Modelle (inkl. Thorsten-Stimmen):[https://huggingface.co/rhasspy/piper-voices](https://huggingface.co/rhasspy/piper-voices)
   https://github.com/ggml-org/whisper.cpp

   Schlussendlich müssten die Modelle und die Sprachmodule dann im Ordner ~/.config/ai_workstation/models hinterlegt werden.
     
   Ich hätte das gerne mitgeliefert, aber da zeigt GitHub Grenzen, daher ein kleiner Umweg 😒
   
   Wer die Sprachsynthese nicht benutzen will, kann in der ~/-config/ai_workstation/projekt.ini
   den Eintrag:
   [Voice]
   Enabled = 1
   
   auf Enabled = 0 editieren.
   
   Damit ist das Modul abgeschaltet. Wer alles installiert hat, kann die Sprachmodule über das Menu Tools-Sprachsystem
   wieder einschalten und mit der Workstation reden.

## Verwendung

```bash
./ai_workstation [OPTIONEN]
```

### Wichtige Parameter

Es werden keine Kommandozeilen-Parameter außer `--help` angenommen.

### Beispiel

```bash
./ai_workstation --help
```

## Dokumentation

Falls Doxygen installiert ist, kann die Dokumentation über das beiliegende `Doxyfile` erzeugt werden:

```bash
doxygen Doxyfile
```

## Projektstruktur

```text
ai_workstation/
├── include/                 # Header-Dateien (.h / .hpp)
├── src/                     # Quellcode (.cpp)
├── lib/                     # Externe Bibliotheken / Abhängigkeiten
├── po/                      # Internationnalisierungs Dateien
├── Makefile                 # Build-Konfiguration
├── setup_third_party.sh     # Kopieren und Übersetzen der Sprachmodule
└── Doxyfile                 # Doxygen-Konfiguration
```

# Aussichten

Das System ist mittlerweile recht ausgereift und es wäre jetzt schön das auch noch auf Windows zu übertragen.
Anbei liegt eine Datei `Portierung_auf_Windows.md`, in der ein entsprechender Migrationspfad ausgearbeitet ist.
Wer Lust hat, kann sich vielleicht daran einmal versuchen.
Das müsste komplett und recht mühelos mit der Workstation machbar sein.

Viel Erfolg und Spass dabei!
