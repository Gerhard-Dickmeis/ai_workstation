#!/usr/bin/env bash
set -euo pipefail

SRC_DIR="${1:-./src}"
PO_DIR="${2:-./po}"
POT_NAME="${3:-ai_workstation.pot}"
CHARSET="${4:-UTF-8}"
shift 4 || true

FORCE_REBUILD=0
TARGETS=()

for arg in "$@"; do
  if [[ "$arg" == "--rebuild" ]]; then
    FORCE_REBUILD=1
  else
    TARGETS+=("$arg")
  fi
done

if [[ "${#TARGETS[@]}" -eq 0 ]]; then
  TARGETS=("de.po:de" "en.po:en")
fi

for cmd in xgettext msgmerge msgfmt python3; do
  if ! command -v "$cmd" >/dev/null 2>&1; then
    echo "Fehler: '$cmd' wurde nicht gefunden. Bitte GNU gettext installieren." >&2
    exit 1
  fi
done

if [[ ! -d "$SRC_DIR" ]]; then
  echo "Fehler: Quellverzeichnis '$SRC_DIR' nicht gefunden." >&2
  exit 1
fi

mkdir -p "$PO_DIR"
POT_PATH="${PO_DIR}/${POT_NAME}"

TMP_SOURCES="$(mktemp)"
trap 'rm -f "$TMP_SOURCES"' EXIT

# 1. C/C++-Quelldateien deterministisch sammeln
find "$SRC_DIR" -type f \( \
  -name '*.c' -o \
  -name '*.cpp' -o \
  -name '*.cc' -o \
  -name '*.cxx' -o \
  -name '*.h' -o \
  -name '*.hpp' \
\) | LC_ALL=C sort > "$TMP_SOURCES"

# 2. ai_workstation.pot frisch per xgettext erzeugen
xgettext \
  --language=C++ \
  --from-code="$CHARSET" \
  --keyword=_ \
  --force-po \
  --no-wrap \
  --default-domain="${POT_NAME%.pot}" \
  --msgid-bugs-address="" \
  --files-from="$TMP_SOURCES" \
  -o "$POT_PATH"

msgfmt --check -o /dev/null "$POT_PATH"
echo "POT erzeugt und geprüft: '$POT_PATH'"

NOW_DATE="$(date '+%Y-%m-%d %H:%M%z')"

# 3. .po-Dateien aus POT erzeugen oder inkrementell abgleichen
for target in "${TARGETS[@]}"; do
  po_name="${target%%:*}"
  lang_code="${target#*:}"
  po_path="${PO_DIR}/${po_name}"

  if [[ "$FORCE_REBUILD" -eq 1 || ! -f "$po_path" ]]; then
    cp "$POT_PATH" "$po_path"
  else
    if ! msgfmt --check -o /dev/null "$po_path" 2>/dev/null; then
      echo "Hinweis: '$po_path' ist defekt – wird frisch aus '$POT_PATH' neu erzeugt."
      cp "$POT_PATH" "$po_path"
    else
      msgmerge --update --backup=none --no-wrap --previous "$po_path" "$POT_PATH"
    fi
  fi

  python3 -c '
import codecs, json, sys

po_path, lang, now_date = sys.argv[1:4]
is_german = lang.lower().startswith("de")

def unescape_po(s: str) -> str:
    return codecs.decode(s, "unicode_escape")

def read_quoted_block(lines, start_idx):
    # Liest eine Zeile mit `msgid "..."` oder `msgstr "..."` plus evtl. Folgezeilen `"..."`
    first = lines[start_idx].lstrip()
    kw = "msgid " if first.startswith("msgid ") else "msgstr "
    rest = first[len(kw):].strip()

    parts = []
    def take_str(token):
        if len(token) >= 2 and token.startswith("\"") and token.endswith("\""):
            return token[1:-1]
        return ""

    parts.append(take_str(rest))
    idx = start_idx + 1
    while idx < len(lines):
        s = lines[idx].strip()
        if s.startswith("\"") and s.endswith("\"") and not s.startswith("msgid") and not s.startswith("msgstr"):
            parts.append(take_str(s))
            idx += 1
        else:
            break

    return unescape_po("".join(parts)), idx

with open(po_path, "r", encoding="utf-8") as f:
    raw_lines = f.read().splitlines()

# Header-Einträge sauber setzen
lines = []
for line in raw_lines:
    s = line.lstrip()
    if s.startswith("\"Language:"):
        lines.append("\"Language: " + lang + "\\n\"")
    elif s.startswith("\"PO-Revision-Date:"):
        lines.append("\"PO-Revision-Date: " + now_date + "\\n\"")
    else:
        lines.append(line)

if is_german:
    out_lines = []
    i = 0
    n = len(lines)
    while i < n:
        s = lines[i].lstrip()
        if s.startswith("msgid ") and not s.startswith("msgid_plural"):
            # Gesamten Eintrag bis zur Leerzeile sammeln
            j = i
            while j < n and lines[j].strip() != "":
                j += 1
            block = lines[i:j]

            msgid_text = None
            msgstr_span = None
            msgstr_text = None

            k = 0
            while k < len(block):
                bs = block[k].lstrip()
                if bs.startswith("msgid "):
                    val, next_k = read_quoted_block(block, k)
                    if msgid_text is None:
                        msgid_text = val
                    k = next_k
                elif bs.startswith("msgstr "):
                    val, next_k = read_quoted_block(block, k)
                    if msgstr_span is None:
                        msgstr_span = (k, next_k)
                        msgstr_text = val
                    k = next_k
                else:
                    k += 1

            # Header-Eintrag (msgid == "") nicht überschreiben; leere msgstr mit msgid füllen
            if msgid_text and msgstr_span is not None and msgstr_text == "":
                a, b = msgstr_span
                encoded = json.dumps(msgid_text, ensure_ascii=False)
                block[a:b] = [f"msgstr {encoded}"]

            out_lines.extend(block)
            i = j
        else:
            out_lines.append(lines[i])
            i += 1
    lines = out_lines

with open(po_path, "w", encoding="utf-8") as out:
    out.write("\n".join(lines) + "\n")
' "$po_path" "$lang_code" "$NOW_DATE"

  msgfmt --check -o /dev/null "$po_path"
  echo "Geprüft und OK: '$po_path' (Sprache: '$lang_code')"
done