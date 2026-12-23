# MicroVerb II — 16-Bit Digital Reverb (VST3 / AU / Standalone)

Émulation logicielle fidèle du processeur de réverbération numérique **Alesis MicroVerb II (1988)** développée en C++17 avec le framework **JUCE**.

## Caractéristiques techniques
* **Chaîne audio modélisée** : Étage d'entrée analogique à saturation douce, sommation *Matrixed Stereo*, filtrage passe-bas 15 kHz, courbe *Pre-Emphasis / De-Emphasis*, horloge interne cadencée à **31,25 kHz** et quantification **16-bit linéaire**.
* **Les 16 programmes ROM d'usine** :
  * **1 – 4 (SMALL)** : Ambience, Ambience Wide, Small Room, Small Plate
  * **5 – 10 (MEDIUM)** : Sm/Med Room 1 & 2, Medium Room, Med Plate Strong, Med/Large Room, Med Plate Soft
  * **11 – 14 (LARGE)** : Low Diff Vocal, Med/Large Hall, Large Room, Endless Space
  * **15 – 16 (GATE)** : Powergate, Brightgate
* **Formats supportés** :
  * **macOS** : `VST3`, `Audio Unit (AU)` et `Standalone` (Universal Binary `arm64` + `x86_64`)
  * **Windows** : `VST3` et `Standalone` (64-bit `x64`)

## Installation
* **macOS** : Copiez `MicroVerb II.vst3` dans `/Library/Audio/Plug-Ins/VST3/` et `MicroVerb II.component` dans `/Library/Audio/Plug-Ins/Components/`.
* **Windows** : Copiez `MicroVerb II.vst3` dans `C:\Program Files\Common Files\VST3\`.
