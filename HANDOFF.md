# HANDOFF

**Stand (29.12.2026):** 1.2 ist gebaut und ausgeliefert. Rückmeldung vom Einsatz auf echtem Windows steht noch aus.

**Offen**
- Steht im Fenster unten rechts „Grafikkarte“, „Windows“ oder „Scheibe“? Blitzen Untermenüs (Plugin-Presets in D4WN) noch auf?
- Bei „Scheibe“: `%APPDATA%\D1MM3R\log.txt` nennt den Grund.
- 1.1 meldete auf dem Ziel-PC (RTX 4070 Ti, 4K) „geht hier nicht“ für den Windows-Effekt, Grund unbekannt.

**Wissen**
- Ursache des Aufblitzens: Untermenüs sind eigene Fenster ganz oben und liegen kurz vor der Scheibe.
- Helle Screenshots mit der Scheibe sind auf echtem Windows bestätigt, OBS noch nicht geprüft.
- Das Original der Farbtabelle liegt während des Abdunkelns in `%APPDATA%\D1MM3R\farben_*.bin` und wird nach einem Absturz beim nächsten Start benutzt.

**Bauen und testen (Linux)**
- `apt-get install g++-mingw-w64-x86-64`, dann `bash build.sh`
- Simulierte Grafikkarte: `DEF=-DFAKE_GAMMA OUT=test.exe bash build.sh`
- `tests/*.c` sind Ersatz-DLLs für `magnification.dll` in Wine (Wine kennt die Funktionen nicht und stürzt sonst ab).

**Entscheidungen**
- Funktion wie der bisher benutzte Dimmer, aber Screenshots und Videos bleiben hell.
- Versionen zweiteilig (1.2, 1.3 …).
