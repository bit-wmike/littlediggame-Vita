# CLAUDE.md – Vita-Port von Little Dig Game (vita/)

Siehe auch `../CLAUDE.md` (Log-Regel, FPS-Schalter, Eckanzeige). Sprache mit Mike: Deutsch.

## Aufbau
- `src/game.c` Logik (Port von game.js, little_guy.js, pixel_bodies/*, hourglass.js, particles.js),
  Zeit in Spielticks (60/s), `setTimeout` → `game_timer_add`. Pixel in einem Array mit `alive`-Flag,
  `grid` = erster lebender Pixel je Zelle, Dunkelheit per exakter Distanztransformation (max. alle 500 ms).
- `src/story.c` Dialoge (Warteschlange, Dauer wie dialogs.js) und Geschichte (deutsch, Anagramm
  „Gil Deschane“ ↔ „Die Schlange“). `src/upgrades.c` Forschungsbaum (Kosten/Voraussetzungen wie Original).
- `src/app.c` Bildschirme, HUD, Forschungslabor, Dialoge, Menüs, Speichern (`save.bin` = POD-Kern + Pixel,
  verdichtet), `settings.ini`. `src/draw.c` Zeichenliste (Dreiecke, Text, Atlas, dynamische Texturen, Clip).
- `src/audio.c` alle Spielgeräusche synthetisiert; drei Kenney-CC0-Klicks.
- `platform/vita/main_vita.c` (vita2d, Log `littledig-log.txt`), `platform/host/main_host.c` (PNG-Screenshots).
- `tools/bot.c` spielt das ganze Spiel (Strategie wie testing/bot.js), `tools/make_atlas.py`, `tools/make_art.py`.

## Regeln
- GPU: kein Zeichenaufruf > 65535 Vertices (present teilt bei 30000).
- sce_sys-PNGs als 8-Bit-Palette (sonst graue LiveArea).
- Nach Änderungen an `src/game.h` alle Build-Verzeichnisse löschen (Struct-Layout, `SAVE_VERSION` erhöhen,
  wenn sich der gespeicherte Teil ändert).
- Vor jeder Version: `make bot && ./build/bot 1 2` (muss gewinnen), Host-Screenshots ansehen, `make TARGET=vita vpk`.
