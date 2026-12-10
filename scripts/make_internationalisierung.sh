#chmod +x erzeuge_pot.sh erzeuge_po_aus_pot.sh

# 0. Internationalisierung isolieren.
./suche_gettext.sh ./src treffer.txt

# 1. POT erstellen (bleibt immer sauber ohne vorausgefüllte msgstr)
./erzeuge_pot.sh treffer.txt messages.pot UTF-8

# 2. Deutsche PO aus der POT ableiten (msgstr = msgid)
./erzeuge_po_aus_pot.sh messages.pot de.po de

# 3. Englische PO aus derselben POT ableiten (msgstr bleibt "" für Übersetzung)
./erzeuge_po_aus_pot.sh messages.pot en.po en
