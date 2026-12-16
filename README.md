# T2F MASTER MIX

**Vocal Restoration & Creative FX Engine** — plugin VST3 / AU pour Windows et Mac.

![Interface](Docs/interface.png)

## Téléchargement

Va dans **Releases → latest** et prends le fichier de ton ordinateur :

- `T2F-Master-Mix-Windows.zip`
- `T2F-Master-Mix-Mac.zip`

L'installation est expliquée dans `INSTALLATION.txt`, à l'intérieur du zip.

## Modules

| Section | Modules |
|---|---|
| Clean & Restore | Neural De-Noise (réseau de neurones RNNoise), Spectral De-Ess, De-Reverb, De-Click & Plosive, Resonance Remover, Clarity |
| Visualiseur | Spectre 3D en temps réel, jauge Purity, profils de voix, Heavy Cleanse, Harmonic Recovery, Live Monitor |
| Vocal FX & Character | Pitch & Tune (auto-tune + formants), Tube / Tape / Warmth, Vocal Space (réverb + delay), Doubler & Chorus, Air & Shine |
| Master Dynamics & Polish | Compresseur optique, EQ dynamique / bande d'air, limiteur final (crêtes réelles), LUFS, auto-gain, sur-échantillonnage jusqu'à 8x |

Plus : presets, comparaison A/B, annuler/rétablir, AI Assist (réglage automatique après 6 secondes d'écoute).

## Compilation

La compilation est automatique sur GitHub (Actions) pour Windows et Mac, avec tests du son
et validation pluginval. Pour compiler soi-même :

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

## Licence

Logiciel gratuit, tous droits réservés (voir `LICENSE`). Le système de licence (essai + clé Gumroad) est désactivé : option CMake `T2F_FREE_EDITION=OFF` pour le réactiver.
Composants inclus : JUCE (licence Starter), RNNoise (BSD), r8brain-free-src (MIT), polices Barlow (OFL).
