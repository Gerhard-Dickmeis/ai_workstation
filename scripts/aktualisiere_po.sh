#!/usr/bin/env bash
set -euo pipefail

TREFFER_FILE="${1:-treffer.txt}"
POT_FILE="${2:-messages.pot}"
CHARSET="${3:-UTF-8}"
shift 3 || true

# Sprachdateien als Paare "po_datei:sprachcode" übergeben
# Standard: "de.po:de" "en.po:en"
if [[ "$#" -gt 0 ]]; then
  TARGETS=("$@")
else
  TARGETS=("de.po:de" "en.po:en")
fi

if ! command -v msgmerge >/dev/null 2>&1; then
  echo "Fehler: 'msgmerge' wurde nicht gefunden. Bitte GNU gettext installieren." >&2
  exit 1
fi

if [[ ! -f "$TREFFER_FILE" ]]; then
  echo "Fehler: Trefferdatei '$TREFFER_FILE' nicht gefunden." >&2
  exit 1
fi

TMP_ENTRIES="$(mktemp)"
trap 'rm -f "$TMP_ENTRIES"' EXIT

# 1. Strings aus treffer.txt extrahieren
while IFS= read -r line; do
  prefix="${line%%:*}"
  rest="${line#*:}"
  lineno="${rest%%:*}"
  code="${rest#*:}"

  python3 -c '
import re, sys

ref, code = sys.argv[1], sys.argv[2]
pattern = re.compile(r"_\(\"((?:\\.|[^\"\\])*)\"\)")
for m in pattern.finditer(code):
    print(f"{ref}\t{m.group(1)}")
' "${prefix}:${lineno}" "$code"
done < "$TREFFER_FILE" > "$TMP_ENTRIES"

# 2. Saubere .pot-Datei schreiben (msgstr bleibt immer leer)
cat <<EOF > "$POT_FILE"
# SOME DESCRIPTIVE TITLE.
# Copyright (C) YEAR THE PACKAGE'S COPYRIGHT HOLDER
# This file is distributed under the same license as the PACKAGE package.
# FIRST AUTHOR <EMAIL@ADDRESS>, YEAR.
#
#, fuzzy
msgid ""
msgstr ""
"Project-Id-Version: PACKAGE VERSION\n"
"Report-Msgid-Bugs-To: \n"
"POT-Creation-Date: $(date '+%Y-%m-%d %H:%M%z')\n"
"PO-Revision-Date: YEAR-MO-DA HO:MI+ZONE\n"
"Last-Translator: FULL NAME <EMAIL@ADDRESS>\n"
"Language-Team: LANGUAGE <LL@li.org>\n"
"Language: \n"
"MIME-Version: 1.0\n"
"Content-Type: text/plain; charset=${CHARSET}\n"
"Content-Transfer-Encoding: 8bit\n"

EOF

python3 -c '
import sys
from collections import OrderedDict

entries = OrderedDict()
with open(sys.argv[1], "r", encoding="utf-8", errors="replace") as f:
    for raw in f:
        raw = raw.rstrip("\n")
        if "\t" not in raw:
            continue
        ref, msg = raw.split("\t", 1)
        entries.setdefault(msg, []).append(ref)

with open(sys.argv[2], "a", encoding="utf-8") as out:
    for msg, refs in entries.items():
        for ref in refs:
            out.write(f"#: {ref}\n")
        out.write(f"msgid \"{msg}\"\n")
        out.write("msgstr \"\"\n\n")
' "$TMP_ENTRIES" "$POT_FILE"

echo "Aktualisiert: '$POT_FILE'"

# 3. Bestehende .po-Dateien mit msgmerge abgleichen
NOW_DATE="$(date '+%Y-%m-%d %H:%M%z')"

for target in "${TARGETS[@]}"; do
  po_file="${target%%:*}"
  lang_code="${target#*:}"

  if [[ -f "$po_file" ]]; then
    msgmerge --update --backup=none --previous "$po_file" "$POT_FILE"
  else
    # Falls die .po-Datei noch nicht existiert, aus .pot anlegen
    cp "$POT_FILE" "$po_file"
  fi

  # Bei Deutsch (de) noch leere msgstr-Einträge mit msgid auffüllen
  python3 -c '
import re, sys

po_path, lang, now_date = sys.argv[1:4]
is_german = lang.lower().startswith("de")

with open(po_path, "r", encoding="utf-8") as f:
    content = f.read()

blocks = re.split(r"\n\s*\n", content.strip())
if not blocks:
    sys.exit(0)

# Header aktualisieren
header = blocks[0]
header = re.sub(r"^\"Language: .*\"$", f"\"Language: {lang}\"", header, flags=re.M)
header = re.sub(r"^\"PO-Revision-Date: .*\"$", f"\"PO-Revision-Date: {now_date}\"", header, flags=re.M)

out_blocks = [header]

for block in blocks[1:]:
    m_id = re.search(r"^msgid \"((?:\\.|[^\"\\])*)\"$", block, flags=re.M)
    m_str = re.search(r"^msgstr \"((?:\\.|[^\"\\])*)\"$", block, flags=re.M)
    if m_id and m_str and is_german and m_str.group(1) == "":
        msgid_val = m_id.group(1)
        block = re.sub(r"^msgstr \".*\"$", f"msgstr \"{msgid_val}\"", block, flags=re.M)
    out_blocks.append(block)

with open(po_path, "w", encoding="utf-8") as out:
    out.write("\n\n".join(out_blocks) + "\n")
' "$po_file" "$lang_code" "$NOW_DATE"

  echo "Aktualisiert: '$po_file' (Sprache: '$lang_code')"
done
