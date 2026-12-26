#!/bin/bash

# Beendet das Skript sofort, falls ein Fehler auftritt
set -e

# Prüfen, ob wir uns in einem Git-Repository befinden
if ! git rev-parse --is-inside-work-tree > /dev/null 2>&1; then
    echo "Fehler: Dies ist kein Git-Repository."
    exit 1
fi

# Aktuellen Branch-Namen automatisch ermitteln
CURRENT_BRANCH=$(git branch --show-current)

echo "========================================================"
echo "ACHTUNG: Die gesamte Git-Historie für '$CURRENT_BRANCH'"
echo "wird unwiderruflich gelöscht!"
echo "Alle aktuellen Dateien bleiben jedoch erhalten."
echo "========================================================"
read -p "Möchtest du fortfahren? (j/n): " CONFIRM

if [[ "$CONFIRM" != "j" && "$CONFIRM" != "J" ]]; then
    echo "Vorgang abgebrochen."
    exit 0
fi

echo "1. Erstelle neuen Branch ohne Historie..."
git checkout --orphan temp_clean_branch

echo "2. Füge alle aktuellen Dateien hinzu..."
git add -A

echo "3. Erstelle neuen initialen Commit..."
git commit -m "Initialer Commit (Historie bereinigt)"

echo "4. Lösche alten Branch '$CURRENT_BRANCH'..."
git branch -D "$CURRENT_BRANCH"

echo "5. Benenne neuen Branch in '$CURRENT_BRANCH' um..."
git branch -m "$CURRENT_BRANCH"

echo "6. Bereinige alten Speicherplatz..."
git gc --aggressive --prune=all

echo "========================================================"
echo "Fertig! Die lokale Historie wurde erfolgreich gelöscht."
echo "========================================================"

# Optional: Direkt auf den Remote-Server pushen
if git remote | grep -q "origin"; then
    read -p "Möchtest du den neuen Stand jetzt auf 'origin' erzwingen (git push -f)? (j/n): " PUSH_CONFIRM
    if [[ "$PUSH_CONFIRM" == "j" || "$PUSH_CONFIRM" == "J" ]]; then
        git push -f origin "$CURRENT_BRANCH"
        echo "Erfolgreich auf den Server gepusht!"
    else
        echo "Hinweis: Führe später 'git push -f origin $CURRENT_BRANCH' aus, um den Server zu aktualisieren."
    fi
fi
