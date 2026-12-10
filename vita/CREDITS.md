# Mitwirkende und Lizenzen (Vita-Port)

- **Originalspiel:** „Little Dig Game“ von Alexander Douglas (bicken-bones), MIT-Lizenz
  (`../LICENSE`, Copyright (c) 2025 Alexander Douglas). Spielmechanik, Balance, Geschichte und
  alle Pixelgrafiken (Avatare, Siegesbild/Niederlagebild, Banner aus `../static/`) stammen aus dem
  Original. Der Port ist eine Neuimplementierung in C; der JavaScript-Code diente nur als Vorlage.
- **Vita-Port:** bit-wmike – C-Code, deutsche Texte, Steuerung, Layout, eigene Pixel-Icons
  (`tools/make_atlas.py`) und LiveArea-Bilder (`tools/make_art.py`, im Stil des Originals erzeugt).
- **Schrift:** Murecho (The Murecho Project Authors), SIL Open Font License 1.1
  (`assets/fonts/OFL-Murecho.txt`).
- **Menü-Klicks:** Kenney (kenney.nl) Interface Sounds, CC0 (`assets/sfx/License-Kenney.txt`):
  `confirmation_002.ogg`, `error_002.ogg`, `select_001.ogg`.
- **Alle übrigen Geräusche** (Graben, Tode, Zischen, Funk, Schild, Schlange …) werden beim Start im
  Spiel synthetisiert (`src/audio.c`); die Original-Soundeffekte (Sonniss/Pixabay) sind nicht enthalten.
- **Bibliotheken:** stb_truetype, stb_vorbis, stb_image_write (Sean Barrett, Public Domain/MIT),
  vita2d und VitaSDK (MIT bzw. jeweilige Lizenzen).
- Weggelassen: Online-Funktionen des Originals (Analytics), Font-Awesome-Symbole (durch eigene
  Pixel-Icons ersetzt), Webfonts.

Der Port steht wie das Original unter der MIT-Lizenz.
