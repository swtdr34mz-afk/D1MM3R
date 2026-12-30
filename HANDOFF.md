# HANDOFF

**Stand (30.12.2026):** 1.9 ist gebaut und ausgeliefert: kein helles Aufblitzen mehr beim Nachziehen (simuliert mit 0 bis 600 ms trägen Monitoren: höchstens 1 % Sprung). 1.8: neues Icon. 1.7: Monitorlicht ohne Ruckeln (nur simuliert geprüft). 1.6: Regler „Warm“ und Option „Monitorlicht mitregeln“ (DDC/CI über `dxva2`), beides nur mit simulierten Monitoren geprüft. Davor 1.5: kompaktes Fenster (Schalter oben neben den Reitern) plus die Maus-Funktion aus 1.4 (`mouse.h`, Hook in `main.cpp`). 1.3 lief auf dem Ziel-PC (RTX 4070 Ti, zwei Bildschirme) mit „Grafikkarte“, Aufblitzen der Menüs weg.

**Offen**
- Monitorlicht: Beide Monitore am Ziel-PC machen mit, 1.6 ruckelte, 1.8 blitzte ab und zu hell auf. Ist 1.9 ruhig? Blitzt es auch in Ruhe weiter, kommt es vom Monitor selbst (dynamischer Kontrast, Adaptive Sync), denn in Ruhe sendet D1MM3R nichts. Bleibt „Warm“ aus OBS-Aufnahmen draußen?
- Maus-Wechsel auf echtem Windows bestätigen (zwei 4K-Bildschirme übereinander, unterschiedliche Skalierung).
- OBS-Aufnahme mit 1.2/1.3 noch nicht bestätigt.
- Der Windows-Effekt meldete in 1.1 auf dem Ziel-PC „geht hier nicht“, Grund unbekannt (`%APPDATA%\D1MM3R\log.txt`). Nur wichtig, falls die Grafikkarte ausfällt, z. B. mit HDR.

**Wissen**
- Weiches Monitorlicht: nach unten regelt zuerst die Grafikkarte, 500 ms nach der letzten Bewegung zieht der Monitor in Schritten von rund 1 % nach. `soft()` gleicht mit einem absichtlich verzögerten, geglätteten Wert aus (`hwTick`), damit es nie vor dem Monitor heller wird. Nach oben geht der Monitor sofort in 4-%-Schritten, weil die Grafikkarte nicht heller als normal kann.
- Monitorlicht: 100 bis 50 % macht der Monitor (bis auf sein Minimum), darunter Grafikkarte und Scheibe (`soft()`). Alle Befehle in eigenem Thread, jeder dauert rund 50 ms. Die ursprüngliche Helligkeit steht als `hw0` unter der Monitor-ID in `settings.ini`, solange sie verändert ist, und wird beim nächsten Start zurückgestellt.
- Warm: Blau bis 50 %, Grün bis 76 %; kein Farbkanal darf unter die Windows-Grenze (`s.lowest`), deshalb wird das Bild unter etwa 70 % Helligkeit wieder neutraler, außer das Monitorlicht übernimmt.
- Ursache des Aufblitzens: Untermenüs sind eigene Fenster ganz oben und liegen kurz vor der Scheibe.
- Helle Screenshots mit der Scheibe sind auf echtem Windows bestätigt, OBS noch nicht geprüft.
- Das Original der Farbtabelle liegt während des Abdunkelns in `%APPDATA%\D1MM3R\farben_*.bin` und wird nach einem Absturz beim nächsten Start benutzt.
- „Dieses Fenster hell lassen“ mit Grafikkarte: das Fenster wird um denselben Faktor heller gemalt, Weiß ist die Grenze.
- Maus: der Hook läuft in einem eigenen Thread, sonst ruckelt die Maus. Er setzt aus, wenn ein Spiel die Maus einsperrt. Über Fenstern mit Administratorrechten greift er vermutlich nicht. Nur für genau zwei Bildschirme.

**Bauen und testen (Linux)**
- Maus: `tests/mouse_map.cpp` (Rechnung) und `DEF=-DFAKE_SPLIT` (ein hoher Bildschirm 1280x1440 zählt als zwei), in Wine mit `explorer /desktop=t,1280x1440`; Wine mit leerer Umgebung starten (`env -i`), sonst stürzt es ab
- `apt-get install g++-mingw-w64-x86-64`, dann `bash build.sh`
- Simulierte Monitore: `-DFAKE_HW` (Werte unter `[fake]` in `settings.ini`, `HWONE=1` = der zweite macht nicht mit)
- Simulierte Grafikkarte: `DEF=-DFAKE_GAMMA OUT=test.exe bash build.sh`
- `tests/*.c` sind Ersatz-DLLs für `magnification.dll` in Wine (Wine kennt die Funktionen nicht und stürzt sonst ab).

**Entscheidungen**
- Icon: Bildschirm, halb hell, halb dunkel, in Orange (das alte war mit P0RT4L zu verwechseln). Gezeichnet von `tests/make_icon.py`: `python3 tests/make_icon.py app.ico`.
- Funktion wie der bisher benutzte Dimmer, aber Screenshots und Videos bleiben hell.
- Versionen zweiteilig (1.2, 1.3 …).
