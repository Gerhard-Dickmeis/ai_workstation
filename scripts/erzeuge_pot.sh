#!/usr/bin/env bash
set -euo pipefail

INPUT_FILE="${1:-treffer.txt}"
POT_FILE="${2:-messages.pot}"
CHARSET="${3:-UTF-8}"

if [[ ! -f "$INPUT_FILE" ]]; then
  echo "Fehler: Eingabedatei '$INPUT_FILE' nicht gefunden." >&2
  exit 1
fi

TMP_ENTRIES="$(mktemp)"
trap 'rm -f "$TMP_ENTRIES"' EXIT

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
done < "$INPUT_FILE" > "$TMP_ENTRIES"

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
        # In der .pot-Datei bleibt msgstr grundsätzlich leer
        out.write("msgstr \"\"\n\n")
' "$TMP_ENTRIES" "$POT_FILE"

echo "Saubere POT-Datei erstellt: '$POT_FILE'"
