#!/bin/bash

# Bei Fehlern sofort abbrechen
set -e

# Zielverzeichnis definieren
TARGET_DIR="third_party"

echo "Erstelle und wechsle in das Verzeichnis: $TARGET_DIR"
mkdir -p "$TARGET_DIR"
cd "$TARGET_DIR"

# 1. whisper.cpp klonen oder aktualisieren
if [ ! -d "whisper.cpp" ] && [ ! -d "whisper" ]; then
    echo "Klone whisper.cpp..."
    git clone https://github.com/ggml-org/whisper.cpp.git
else
    echo "whisper.cpp ist bereits vorhanden. Aktualisiere..."
    if [ -d "whisper.cpp" ]; then
        cd whisper.cpp && git pull && cd ..
    elif [ -d "whisper" ]; then
        cd whisper && git pull && cd ..
    fi
fi

# whisper.cpp in 'whisper' umbenennen (falls noch nicht geschehen), da das Build-Setup es so erwartet
if [ -d "whisper.cpp" ]; then
    echo "Benenne whisper.cpp in whisper um..."
    mv whisper.cpp whisper
fi

# 2. Piper (vorkompiliertes Release) herunterladen und entpacken
if [ ! -d "piper" ]; then
    echo "Lade Piper herunter..."
    wget https://github.com/rhasspy/piper/releases/download/2023.11.14-2/piper_linux_x86_64.tar.gz
    echo "Entpacke Piper..."
    tar -xzf piper_linux_x86_64.tar.gz
    rm piper_linux_x86_64.tar.gz
else
    echo "Piper-Ordner ist bereits vorhanden."
fi

# 3. Starte Build für whisper
echo "Starte Build der libs für whisper..."
cd whisper
make
cd ..

echo "Fertig! Alle Komponenten befinden sich im Ordner '$TARGET_DIR'."
