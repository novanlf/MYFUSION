# SpectralFusion

Plugin effetto (VST3 + AU + Standalone) di risintesi spettrale in tempo reale con sidechain, ispirato all'architettura di iFeature FUSION 2.
Codice originale, per uso personale. JUCE 8, C++20, CMake.

## Build

Serve CMake >= 3.22, un compilatore C++20 (Xcode 14+ / VS 2022 / GCC 11+) e Git (per scaricare JUCE).

    # macOS (VST3 + AU, binario universale)
    cmake -B build -G Xcode
    cmake --build build --config Release

    # Windows (VS 2022)
    cmake -B build -G "Visual Studio 17 2022" -A x64 -DSF_COPY_AFTER_BUILD=OFF
    cmake --build build --config Release

    # JUCE gia' presente sul disco (nessun download)
    cmake -B build -DJUCE_PATH=/percorso/a/JUCE

Con `SF_COPY_AFTER_BUILD=ON` (default) i plugin vengono copiati in ~/Library/Audio/Plug-Ins/{VST3,Components}.
Su Windows il VST3 si trova in `build/SpectralFusion_artefacts/Release/VST3/`: copialo in `C:\Program Files\Common Files\VST3`.
Poi in Ableton Live 12/13: Preferences > Plug-ins > Rescan. Il plugin compare in Plug-ins > VST3/AU (categoria Fx).
Sidechain: sulla traccia del plugin usa il menu "Audio From" del bus sidechain (in Live: il selettore Sidechain del plugin).

Test del solo motore DSP (senza JUCE, per verificare latenza/pitch/MELD):

    g++ -std=c++20 -O2 -ISource tests/engine_test.cpp Source/SpectralEngine.cpp -o engine_test && ./engine_test

## Cosa fa

- **STFT** 1024/2048/4096, overlap 75%, finestra di Hann in analisi e sintesi (ricostruzione perfetta). Latenza = dimensione FFT,
  riportata all'host con setLatencySamples; il dry e' ritardato dello stesso numero di campioni (Mix allineato al campione).
- **Pitch tracking** YIN (35 Hz-1200 Hz) + raffinamento spettrale della F0 sulle armoniche.
- **Resynth** 0-100%: filtraggio spettrale a pettine sulle parziali, elimina il rumore inter-armonico.
  Engine **Modern** (chirurgico, lobi stretti, pavimento -80 dB) / **Classic** (lobi larghi, pavimento -34 dB, tilt di decadimento, saturazione leggera).
- **MELD**: pad X/Y + 10 modalita'. X = trasferimento di timbro/formanti/inviluppo, Y = trasferimento di pitch/armonia (con "Octave fold").
  Modalita': Envelope, Cross Synth, Spectral Gate, Spectral Max, Spectral Min, Ducking, Phase Swap, Spectral Add, Band Vocoder, Harmonic Mask.
- **Harmonic Sculpting**: Emphasis (Linear/Exponential/Logarithmic/Bell/High-Shelf + Focus), Split bipolare (-100% dispari ... +100% pari),
  Shift formanti in semitoni e in Hz (la F0 non cambia), Comp spettrale (livella la densita' armonica).
- **Low-End**: F-Boost (fino a +12 dB), Root (isola la fondamentale), Color (bass autotune su 5 scale + tonalita' + glide),
  Preserve Low End (60/100/150 Hz, crossover a fase zero nel dominio spettrale).
- **8 LFO**: editor a punti/curve, Sync 1/32...8 battute (anche terzine e puntati) o Free Hz, Free/Retrigger/One-Shot, bipolare/unipolare.
- **Modulazione drag-and-drop**: trascina il blocco viola dell'LFO su una manopola. Click destro sulla manopola: profondita' (bipolare) / rimozione.
  Alt+click = rimuove tutte le modulazioni. L'anello viola mostra il range, il punto viola il valore live.
- **Manopole**: trascina in verticale, Shift = fine, rotellina (Shift = fine), doppio click = reset, Ctrl/Cmd + doppio click = inserisci valore.
- **Preset Manager**: menu per categorie (Bass, Vocals, Synths, Drums, FX, User), frecce < >, Save, Delete, Init, 18 preset di fabbrica.
  I preset utente sono file `.sfpreset` (XML) in `Documents/SpectralFusion/Presets/<Categoria>/`.
- **Stato**: tutto passa da AudioProcessorValueTreeState + modulazioni e forme LFO nello stesso albero, quindi automazioni, rack (.adg) e
  preset del dispositivo di Live (.adv/.adg) salvano e ricaricano lo stato completo. I `.vstpreset`/`.adg` li scrive l'host, non il plugin.
- **UI** scura, ridimensionabile liberamente, analizzatore con spettro in ingresso (ciano), spettro risintetizzato (arancio), inviluppo (bianco), F0 e F0 del sidechain.

## Note oneste

- Il motore DSP e' stato compilato e verificato con test automatici (identita' sample-exact, latenza, pitch shift, resynth, 10 modalita' MELD, stress).
- La parte JUCE (processor, preset, LFO, editor) NON e' stata compilata dove e' stata scritta (JUCE non era disponibile): alla prima build possono servire
  piccole correzioni di compilazione. Mandami l'output degli errori e le sistemo.
- Limite fisico dell'FFT: sotto circa 4 bin di spaziatura tra le armoniche (es. F0 < ~85 Hz a 2048 punti, < ~43 Hz a 4096) le parziali non sono risolvibili:
  per bassi molto gravi usa 4096.
- Sidechain assente o silenzioso: MELD viene bypassato automaticamente.
- JUCE e' sotto licenza AGPLv3/commerciale: per uso personale non ci sono problemi.
