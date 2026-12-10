#!/usr/bin/env bash
set -euo pipefail

POT_FILE="${1:-messages.pot}"
PO_FILE="${2:-de.po}"
LANG_CODE="${3:-de}"

if [[ ! -f "$POT_FILE" ]]; then
  echo "Fehler: POT-Datei '$POT_FILE' nicht gefunden." >&2
  exit 1
fi

NOW_DATE="$(date '+%Y-%m-%d %H:%M%z')"

python3 -c '
import re, sys

pot_path, po_path, lang, now_date = sys.argv[1:5]
is_german = lang.lower().startswith("de")

with open(pot_path, "r", encoding="utf-8") as f:
    content = f.read()

# Header-Block (alles vor dem ersten nicht-leeren msgid nach dem leeren header-msgid)
parts = content.split("\n\n")
if not parts:
    sys.exit(1)

header = parts[0]
header = re.sub(r"^\"Language: .*\"$", f"\"Language: {lang}\"", header, flags=re.M)
header = re.sub(r"^\"PO-Revision-Date: .*\"$", f"\"PO-Revision-Date: {now_date}\"", header, flags=re.M)

out_blocks = [header]

for block in parts[1:]:
    block = block.strip()
    if not block:
        continue

    # Suche msgid "..."
    m_id = re.search(r"^msgid \"((?:\\.|[^\"\\])*)\"$", block, flags=re.M)
    m_str = re.search(r"^msgstr \"((?:\\.|[^\"\\])*)\"$", block, flags=re.M)

    if m_id and m_str:
        msgid_val = m_id.group(1)
        msgstr_val = m_str.group(1)

        # Nur befüllen, wenn msgstr noch leer ist und Sprache Deutsch ist
        if msgstr_val == "" and is_german:
            block = re.sub(
                r"^msgstr \".*\"$",
                f"msgstr \"{msgid_val}\"",
                block,
                flags=re.M,
            )

    out_blocks.append(block)

with open(po_path, "w", encoding="utf-8") as out:
    out.write("\n\n".join(out_blocks) + "\n")
' "$POT_FILE" "$PO_FILE" "$LANG_CODE" "$NOW_DATE"

echo "PO-Datei erstellt: '$PO_FILE' (Sprache: '$LANG_CODE')"
