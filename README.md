# Dr. Paffetti – Fill Machine

Generatore di fill di batteria (VST3 / AU, macOS) per house, tech house e techno – powered by Black Loops.
10 kit veri (3 acustici registrati, 7 drum machine campionate) e scansione delle cartelle di one-shot dell'utente.

- `Samples/` – i kit pronti (FLAC 48 kHz / 24 bit) + `kits.json`; `tools/build_kits.py` li ricrea dalle librerie originali, `tools/make_pack.py` li unisce in `Samples.drppak` (lo fa la build Mac).
- `Source/Kits.*` – caricamento dei kit; `Source/SampleScanner.*` – riconoscimento dei one-shot e kit dai tuoi campioni.

- `Source/DrumVoices.h` – motore a campioni (velocity, variazioni, choke) e uscita (drive, room, CLEAN/TAPE/SP-12).
- `Source/FillGenerator.*` – i 12 tipi di fill, gli strati SNARE/TOMS/PERC/CYMBAL, FX, crash.
- `Source/Renderer.h` – stampa del fill in audio: swing, humanize, stutter, reverse, sweep, loop di ascolto.
- `Source/PluginProcessor.*` – parametri, AUTO a tempo, nota C0, note GM, export MIDI/WAV.
- `Source/PluginEditor.*` – interfaccia (palette calda, schermo con la griglia del fill, trascinamento).
- `.github/workflows/build-mac.yml` – compilazione universale per Mac, test auval/pluginval, installer .pkg.
- `Tests/` – banco di prova (Linux) e host di prova che carica il VST3.

Compilare: `cmake -B build -DJUCE_DIR=/percorso/JUCE && cmake --build build --config Release`
