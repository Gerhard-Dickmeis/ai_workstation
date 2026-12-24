#!/usr/bin/env bash

# Bricht das Skript bei Fehlern oder ungesetzten Variablen sofort ab
set -euo pipefail

TARGET_BRANCH="main"
SOURCE_BRANCH="develop"

echo "=== Git Merge Workflow: ${SOURCE_BRANCH} -> ${TARGET_BRANCH} ==="

# 1. Sicherstellen, dass das Arbeitsverzeichnis sauber ist
if [ -n "$(git status --porcelain)" ]; then
    echo "Fehler: Es gibt ungespeicherte oder ungetrackte Änderungen." >&2
    echo "Bitte comitten oder stashen Sie Ihre Änderungen, bevor Sie das Skript ausführen." >&2
    exit 1
fi

# 2. Lokale Referenzen von Remote aktualisieren (falls Remote vorhanden)
if git remote | grep -q 'origin'; then
    echo "Hole aktuelle Remote-Daten ab..."
    git fetch origin
fi

# 3. Source-Branch (develop) vorbereiten
echo "Wechsle zu '${SOURCE_BRANCH}'..."
git checkout "${SOURCE_BRANCH}"

if git remote | grep -q 'origin'; then
    if git rev-parse --verify "origin/${SOURCE_BRANCH}" >/dev/null 2>&1; then
        echo "Aktualisiere '${SOURCE_BRANCH}' via rebase..."
        git pull --rebase origin "${SOURCE_BRANCH}"
    fi
fi

# 4. Target-Branch (main) vorbereiten
echo "Wechsle zu '${TARGET_BRANCH}'..."
git checkout "${TARGET_BRANCH}"

if git remote | grep -q 'origin'; then
    if git rev-parse --verify "origin/${TARGET_BRANCH}" >/dev/null 2>&1; then
        echo "Aktualisiere '${TARGET_BRANCH}'..."
        git pull --ff-only origin "${TARGET_BRANCH}"
    fi
fi

# 5. Merge durchführen
echo "Führe Merge durch: '${SOURCE_BRANCH}' in '${TARGET_BRANCH}'..."
git merge --no-ff "${SOURCE_BRANCH}" -m "Merge branch '${SOURCE_BRANCH}' into '${TARGET_BRANCH}'"

# 6. Optional: Änderungen auf Remote pushen
if git remote | grep -q 'origin'; then
    read -rp "Möchten Sie '${TARGET_BRANCH}' zu origin pushen? (j/N): " PUSH_CONFIRM
    if [[ "${PUSH_CONFIRM}" =~ ^[jJyY]$ ]]; then
        echo "Pushe '${TARGET_BRANCH}' zu origin..."
        git push origin "${TARGET_BRANCH}"
    else
        echo "Push für '${TARGET_BRANCH}' übersprungen."
    fi
fi

# 7. Zurück zu develop wechseln für die Weiterarbeit
echo "Wechsle zurück zu '${SOURCE_BRANCH}'..."
git checkout "${SOURCE_BRANCH}"

echo "=== Erfolgreich abgeschlossen. Sie befinden sich wieder auf Branch '${SOURCE_BRANCH}'. ==="
