# HANDOFF

**Stand (30.12.2026):** 1.5 ist gebaut und ausgeliefert: kompaktes Fenster (Schalter oben neben den Reitern) plus die Maus-Funktion aus 1.4 (`mouse.h`, Hook in `main.cpp`). 1.3 lief auf dem Ziel-PC (RTX 4070 Ti, zwei Bildschirme) mit „Grafikkarte“, Aufblitzen der Menüs weg.

**Offen**
- Maus-Wechsel auf echtem Windows bestätigen (zwei 4K-Bildschirme übereinander, unterschiedliche Skalierung).
- OBS-Aufnahme mit 1.2/1.3 noch nicht bestätigt.
- Der Windows-Effekt meldete in 1.1 auf dem Ziel-PC „geht hier nicht“, Grund unbekannt (`%APPDATA%\D1MM3R\log.txt`). Nur wichtig, falls die Grafikkarte ausfällt, z. B. mit HDR.

**Wissen**
- Ursache des Aufblitzens: Untermenüs sind eigene Fenster ganz oben und liegen kurz vor der Scheibe.
- Helle Screenshots mit der Scheibe sind auf echtem Windows bestätigt, OBS noch nicht geprüft.
- Das Original der Farbtabelle liegt während des Abdunkelns in `%APPDATA%\D1MM3R\farben_*.bin` und wird nach einem Absturz beim nächsten Start benutzt.
- „Dieses Fenster hell lassen“ mit Grafikkarte: das Fenster wird um denselben Faktor heller gemalt, Weiß ist die Grenze.
- Maus: der Hook läuft in einem eigenen Thread, sonst ruckelt die Maus. Er setzt aus, wenn ein Spiel die Maus einsperrt. Über Fenstern mit Administratorrechten greift er vermutlich nicht. Nur für genau zwei Bildschirme.

**Bauen und testen (Linux)**
- Maus: `tests/mouse_map.cpp` (Rechnung) und `DEF=-DFAKE_SPLIT` (ein hoher Bildschirm 1280x1440 zählt als zwei), in Wine mit `explorer /desktop=t,1280x1440`; Wine mit leerer Umgebung starten (`env -i`), sonst stürzt es ab
- `apt-get install g++-mingw-w64-x86-64`, dann `bash build.sh`
- Simulierte Grafikkarte: `DEF=-DFAKE_GAMMA OUT=test.exe bash build.sh`
- `tests/*.c` sind Ersatz-DLLs für `magnification.dll` in Wine (Wine kennt die Funktionen nicht und stürzt sonst ab).

**Entscheidungen**
- Funktion wie der bisher benutzte Dimmer, aber Screenshots und Videos bleiben hell.
- Versionen zweiteilig (1.2, 1.3 …).
