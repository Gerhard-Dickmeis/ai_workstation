#!/usr/bin/env bash

# Zielverzeichnis (Standard: aktuelles Verzeichnis) und Ausgabedatei
TARGET_DIR="${1:-.}"
OUTPUT_FILE="${2:-treffer.txt}"
SEARCH_PATTERN='_("'

# Suche rekursiv in den gewünschten Dateiendungen und speichere das Ergebnis
grep -rnF \
  --include='*.c' \
  --include='*.cpp' \
  --include='*.h' \
  --include='*.hpp' \
  -- "$SEARCH_PATTERN" "$TARGET_DIR" > "$OUTPUT_FILE"

echo "Fertig. Ergebnisse wurden in '$OUTPUT_FILE' gespeichert."