# MicroVerb II — 16-Bit Digital Reverb (VST3 / AU / Standalone)

<p align="center">
  <img src="Resources/screenshot.png" alt="Interface graphique MicroVerb II" width="760">
</p>


Émulation logicielle fidèle du processeur de réverbération numérique **Alesis MicroVerb II (1988)** développée en C++17 avec le framework **JUCE**.

---

## Téléchargement & Installation (v2.0.0)

Les versions compilées prêtes à l'emploi pour **macOS** et **Windows** sont disponibles sur la page **[GitHub Releases](../../releases/latest)** :

* **macOS (Apple Silicon & Intel)** : Téléchargez et lancez **`MicroVerbII-v2.0.0-macOS-Universal.pkg`** (installe automatiquement `VST3`, `AU` et `Standalone`).
* **Windows (64-bit x64)** : Téléchargez **`MicroVerbII-Windows-x64.zip`**, décompressez-le et copiez **l'intégralité du dossier** `MicroVerb II.vst3` dans `C:\Program Files\Common Files\VST3\`.

---

## Compilation locale rapide (Développeurs)

Aucun téléchargement manuel n'est requis : CMake récupère automatiquement **JUCE 8.0.4** lors de la première configuration.

### macOS (Universal Binary `arm64` + `x86_64` — VST3, AU & Standalone)
```bash
git clone https://github.com && cd MicroVerb-II-Plugin
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET="11.0"
cmake --build build --config Release --parallel
```

### Windows 64-bit (Visual Studio 2022 — VST3 & Standalone)
```powershell
git clone https://github.com; cd MicroVerb-II-Plugin
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

---

## Architecture Audio & DSP
* **Étage d'entrée analogique** : Préamplis à saturation douce (`tanh`) avec sommation mono *Matrixed Stereo* vers le convertisseur et maintien intact du trajet *Dry* stéréo (20 kHz).
* **Conversion & Horloge d'époque** : Filtrage anti-aliasing à **15 kHz**, courbe de pré-accentuation (*Pre-Emphasis / De-Emphasis* ±3 dB à 6,5 kHz), horloge interne cadencée à **31,25 kHz** (*Zero-Order Hold*) et quantification **16-bit linéaire** avec dither TPDF.
* **Zéro artefact numérique** : Mute mémoire de 35 ms avec fondu croisé de 8 ms lors des changements de programme, et lissage de 15 ms sur les contrôles `Input`, `Mix` et `Output`.

---

## Les 16 Programmes ROM d'Usine

| N° | Groupe | Programme | Caractère & Usage recommandé |
| :---: | :--- | :--- | :--- |
| **1** | **SMALL** | `SMALL 1 - Ambience` | Très court, espace naturel discret |
| **2** | **SMALL** | `SMALL 2 - Ambience Wide` | Ambience courte avec largeur stéréo accrue |
| **3** | **SMALL** | `SMALL 3 - Small Room` | Petite pièce acoustique équilibrée |
| **4** | **SMALL** | `SMALL 4 - Small Plate` | Plaque courte et brillante (caisses claires, guitares) |
| **5** | **MEDIUM** | `MEDIUM 1 - Sm/Med Room 1` | Pièce petite à moyenne polyvalente |
| **6** | **MEDIUM** | `MEDIUM 2 - Sm/Med Room 2` | Pièce moyenne légèrement plus profonde |
| **7** | **MEDIUM** | `MEDIUM 3 - Medium Room` | Réverbération de salle standard |
| **8** | **MEDIUM** | `MEDIUM 4 - Med Plate Strong` | Plaque moyenne à attaque forte et immédiate |
| **9** | **MEDIUM** | `MEDIUM 5 - Med/Large Room` | Salle moyenne à grande, queue chaleureuse |
| **10** | **MEDIUM** | `MEDIUM 6 - Med Plate Soft` | Plaque moyenne à attaque douce et retardée |
| **11** | **LARGE** | `LARGE 1 - Low Diff Vocal` | Faible diffusion conçue pour préserver l'intelligibilité des voix |
| **12** | **LARGE** | `LARGE 2 - Med/Large Hall` | Grande salle de concert équilibrée |
| **13** | **LARGE** | `LARGE 3 - Large Room` | Très grand volume avec amortissement naturel |
| **14** | **LARGE** | `LARGE 4 - Endless Space` | Décroissance très longue (~15–20 s) pour nappes et synthés |
| **15** | **GATE** | `GATE 1 - Powergate` | Porte brutale typée batterie années 80 (155 ms) |
| **16** | **GATE** | `GATE 2 - Brightgate` | Porte plus brillante et légèrement plus longue (240 ms) |

---

## Ergonomie de l'interface
* **LED bicolore calibrée en dBFS** : Éteinte sous `-48 dBFS`, verte de `-48` à `-12 dBFS`, ambre de `-12` à `-3 dBFS`, et rouge au-delà de `-3 dBFS` (avec maintien des crêtes de 160 ms).
* **Accès direct aux programmes** : Tournez le sélecteur cranté ou cliquez directement sur n'importe quel chiffre (`1` à `16`) autour du cadran.
* **Remise à zéro rapide** : Double-cliquez sur `INPUT`, `MIX` ou `OUTPUT` pour revenir à la valeur nominale (`0.0 dB` / `50 %`).
* **Fenêtre redimensionnable** : Étirez le coin inférieur droit pour adapter l'affichage aux écrans Retina, 4K ou 5K.

---

## Installation & Validation

* **macOS** :
  * Copiez `MicroVerb II.vst3` dans `/Library/Audio/Plug-Ins/VST3/`
  * Copiez `MicroVerb II.component` dans `/Library/Audio/Plug-Ins/Components/`
  * Validation Apple Audio Unit : `auval -v aufx Mcv2 Rdsp`
* **Windows** :
  * Copiez `MicroVerb II.vst3` dans `C:\Program Files\Common Files\VST3\`

---

## Licence

Ce projet est distribué sous licence **GNU General Public License v3.0 (GPL-3.0)** — voir le fichier [LICENSE](LICENSE) pour plus de détails.
