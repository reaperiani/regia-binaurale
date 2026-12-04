# Regia Binaurale

Effetto di monitoraggio stereo per cuffie e in-ear. Ogni canale alimenta una
cassa virtuale, simulata dall'IEM RoomEncoder nella stessa stanza. Il
BinauralDecoder IEM (MagLS, Neumann KU 100) converte il campo Ambisonics
di terzo ordine in un'uscita stereo per cuffie.

## Installazione

Scarica l'archivio della tua piattaforma dalle Releases o dagli artefatti
di GitHub Actions e copia l'intero bundle nel percorso dei plugin:

| Sistema | Formato | Percorso |
|---|---|---|
| Windows x64 | VST3 | `C:\Program Files\Common Files\VST3` |
| Linux x64 | VST3 | `~/.vst3` |
| macOS Intel / Apple Silicon | VST3 | `~/Library/Audio/Plug-Ins/VST3` |
| macOS Intel / Apple Silicon | AU | `~/Library/Audio/Plug-Ins/Components` |

I pacchetti macOS di questa build non sono notarizzati.

In REAPER ricarica la lista dei VST e aggiungi **Regia Binaurale** in
**View → Monitoring FX**. Questo punto della catena resta fuori dal render del
progetto. Per fare A/B, usa **Stereo originale** e pareggia a orecchio il livello
dell'ascolto simulato con **Trim binaurale**. Il trim non cambia lo stereo originale.
**EQ ON/OFF** attiva una curva fissa solo sul binaurale: shelf alto
a 1759 Hz (+3 dB) e campana a 7826,4 Hz (+4,1 dB).

## Controlli

| Posizione | Distanza dalle orecchie | Angolo per cassa | Altezza relativa |
|---|---:|---:|---:|
| Nearfield (iniziale) | 1,20 m | ±30° | 0 m |
| Midfield (dal preset di riferimento) | 2,21 m | ±43,3° | +1,485 m |
| Main | 3,50 m | ±30° | +0,40 m |

I tre pulsanti richiamano solo distanza, angolo e altezza dei monitor.
Trascina una cassa nella pianta per muovere la coppia in modo simmetrico oppure
digita le misure nei campi numerici. Quando la posizione
richiesta non entra nella stanza, la pianta mostra la posizione effettiva.
La stanza iniziale (11,16 × 9,96 × 4,95 m), le attenuazioni delle superfici e i
filtri delle riflessioni riprendono il riferimento RoomEncoder. **Riflessioni**
al 70% riprende la sua attenuazione di −3,84 dB; a 0% rimane il solo suono diretto.

I nomi Nearfield, Midfield e Main identificano posizioni, senza emulare un
modello specifico di cassa. Il plugin non applica una correzione EQ per le in-ear.

## Compilazione

Servono Git, CMake 3.22+ e una toolchain C++20. CMake scarica la revisione fissata
di IEM e il suo submodule JUCE. Per esempio, da Windows con Visual Studio 2022:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Le build GitHub Actions sono scaricabili dalla scheda **Actions**. I tag `v*`
pubblicano i pacchetti nelle **Releases**. Il sorgente corrispondente è il tag
della build, con le dipendenze fissate in `CMakeLists.txt`. Il workflow usa
solo runner standard e non avvia build sui repository privati.

Vedi [LICENSE](LICENSE) e [NOTICE](NOTICE.md) per licenze e attribuzioni.
