# Little Dig Game – PS-Vita-Port

Nativer C-Port (vita2d) von „Little Dig Game“ (Alexander Douglas, MIT). Kein JavaScript-Interpreter:
Logik, Planeten, Arbeiter, Forschungsbaum, Schlange, Sanduhr und Geschichte sind in C nachgebaut,
Texte auf Deutsch. Quellen und Lizenzen: `CREDITS.md`.

## Installation
VPK aus `out/` (`LittleDig_Vita_<version>.vpk`) mit VitaShell installieren. Spielstand, Einstellungen
und Log liegen in `ux0:data/LittleDig/` (`save.bin`, `settings.ini`, `littledig-log.txt`,
`littledig-log_prev.txt`).

## Steuerung
- Steuerkreuz / linker Stick: Zeiger bewegen (R gehalten = schneller)
- ✕: Arbeiter an der nächsten Oberfläche absetzen (halten = wiederholt), □: zufällige Stelle
- △: Forschungslabor (Steuerkreuz wählt, L/R springt zum nächsten erforschbaren Eintrag, ✕ erforscht)
- ○: Dialog schließen / zurück, SELECT: Schild, START: Menü
- Touch: Planet antippen = Arbeiter, Dialog antippen = schließen, Knöpfe antippbar, Forschungsbaum ziehen

## Bauen
```sh
export VITASDK=/usr/local/vitasdk PATH=$VITASDK/bin:$PATH
make TARGET=vita vpk -j8      # out/LittleDig_Vita_<VERSION>.vpk + out/littledig_vita-<VERSION>.elf
make TARGET=host -j8          # build/host/littledig_host (Screenshots, headless)
make bot && ./build/bot 1 2   # spielt das ganze Spiel mit der Logik durch
```
Host: `build/host/littledig_host <frames> <ausgabeordner> [skript]`, Skriptzeilen `<frame> <tasten-hex> [tx ty]`
(oben 1, unten 2, links 4, rechts 8, ✕ 10, ○ 20, △ 40, □ 80, L 100, R 200, START 400, SELECT 800).
Umgebung: `SHOT=f1,f2`, `SHOT_EVERY=n`, `SAVE=<datei>` (Spielstand laden), `AUTOPLAY=<ticks/bild>` (Bot im App-Lauf).
