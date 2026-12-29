# recorDS

Homebrew DS/DSi pour enregistrer de l'audio avec le micro de la console, ecouter
ses enregistrements et regler l'application. Interface tactile sombre et
moderne avec icones (point rouge animé pendant l'enregistrement, icônes sur
tous les boutons), 5 langues (Francais, English, Espanol, Italiano, Deutsch).

## Fonctionnalites

- **Enregistrer** : un bouton REC ; pendant l'enregistrement, boutons
  **Pause/Reprendre** et **Arret**, avec chronometre et taille en direct.
- **Enregistrements** : liste des fichiers du dossier `/recorDS/recordings`,
  touchez un fichier pour l'ecouter (touchez a nouveau pour arreter),
  pagination si la liste est longue. La lecture est **streamee depuis la
  carte SD** : un enregistrement de plusieurs heures se ecoute en entier
  (position `mm:ss / mm:ss` affichee en direct). Bouton **Supprimer** :
  mode suppression avec confirmation avant d'effacer un fichier.
- **Interface** : boutons et panneaux en verre (degrades 1 pixel par
  couleur, reflets), icones brillantes style Frutiger Aero dessinees en
  bitmap (boule d'enregistrement, micro, engrenage, note, hp, crayon,
  bulle, poubelle...), icone de lancement aerographee.
- **Parametres** (sauvegardes dans `/recorDS/data/settings.cfg`) :
  - **Format** : WAV 8 bits ou WAV 16 bits ;
  - **Qualite** : bas (8000 Hz), moyen (16000 Hz), haut (22050 Hz) ;
  - **Nom par defaut** : `record N` automatique (compteur persistant), ou
    demande du nom en fin d'enregistrement (clavier tactile AZERTY/QWERTY/
    QWERTZ selon la langue, touches en tuiles de verre avec dégradé,
    barre espace sous le clavier
    selon la langue, avec Maj / Effacer / Espace / OK / Annuler) ;
  - **Langue** : Francais, English, Espanol, Italiano, Deutsch ;
  - **Theme** : 7 couleurs (fonce, clair, vert/rouge/mauve/rose/bleu
    pastel) — on change de theme en touchant le carre de la couleur
    voulue, applique immediatement et sauvegarde.

## Limites a connaitre

- Les enregistrements sont des **WAV PCM mono**. La DS ne dispose pas de la
  puissance CPU (ni de la memoire) necessaire pour encoder du MP3 ou du
  M4A/AAC en temps reel. Convertissez sur PC si besoin :
  `ffmpeg -i "record 1.wav" -b:a 192k "record 1.mp3"`
- La qualite "haut" (22050 Hz) est la limite raisonnable du micro de la DS.
- La police console de libnds est ASCII : les textes n'utilisent pas
  d'accents.

## Interface

- Theme sombre : fond bleu-nuit, textes clairs, accents colores (rouge pour
  l'enregistrement, vert pour la lecture, jaune pour la pause...).
- Boutons avec coins arrondis (glyphes dedies dans la police, pas d'ASCII).
- Effet verre sur les boutons principaux, calque sur la maquette photo :
  dessines en vraies images bitmap (couche BG2 8bpp derriere la console),
  fond gris sombre subtil plus clair vers le bas, liseré gris lumineux,
  coins arrondis. Les textes restent affiches par la console par-dessus,
  donc ils suivent la langue choisie.
- Icones glossy dessinees en bitmap 16x16 avec reflet blanc et degrade :
  bille rouge brillante (enregistrer / REC), carre bleu avec micro blanc
  (enregistrements), engrenage bleu (parametres), barres pause jaunes,
  triangle lecture vert, carre stop rouge.
- Infos carte SD sur l'ecran du haut : espace total/libre et duree maximale d'enregistrement selon le stockage restant.
- Icones dessinees dans la police console (8x8) : point rouge (rec), carre
  (stop), barres (pause), triangle (lecture), engrenage, note de musique,
  fleches, croix, coche, crayon, bulle, haut-parleur. Le point rouge clignote
  pendant l'enregistrement.
- L'icone du menu DS (`icon.bmp`, 32x32) est generee a partir d'une image
  fournie via `tools/png2icon.py`.

## Compilation (devkitPro / devkitARM)

```bash
export DEVKITPRO=/opt/devkitpro
export DEVKITARM=$DEVKITPRO/devkitARM
make
```

Produit `recorDS.nds`.

## Installation

- **Linker (mode DS)** : copiez `recorDS.nds` sur la carte SD du linker
  (l'acces SD passe par DLDI).
- **DSi** : avec Unlaunch ou hiyaCFW, lancez `recorDS.nds` depuis la SD ; la
  SD interne est accessible nativement en mode DSi.
- Les enregistrements sont ecrits dans `/recorDS/recordings` de la carte SD.

## Tests (sans devkitARM)

Les modules logiques (enregistreur WAV, lecteur, parametres, i18n, clavier)
sont testes sur PC avec un mock de libnds :

```bash
make -f tests/host/Makefile test
make -f tests/host/Makefile check   # verification syntaxique de ui.c/main.c
```

## Outils

- `tools/png2icon.py` : convertit une PNG en `icon.bmp` (32x32, 8bpp,
  BMP devkitARM, palette median-cut) — `python3 tools/png2icon.py img.png icon.bmp`.
- `tools/make_font.py` : regenere `source/app_font_data.h` (police console
  libnds + glyphes d'icones) depuis un checkout libnds —
  `python3 tools/make_font.py <libnds>/source/arm9/default_font.bin source/app_font_data.h`.

## Structure

```
Makefile              build devkitARM (cible recorDS.nds)
icon.bmp              icone 32x32 8bpp du menu DS
source/main.c         machine a etats et ecrans tactiles
source/recorder.c     micro -> WAV streame (double buffer + flush SD)
source/player.c       lecture WAV en streaming (double buffer SD, duree illimitee)
source/settings.c     parametres persistants
source/i18n.c         textes en 5 langues
source/keyboard.c     claviers AZERTY / QWERTY / QWERTZ
source/ui.c           theme sombre, consoles haut/bas, boutons tactiles
source/font_icons.h   codes des glyphes d'icones
source/app_font_data.h police console + icones (genere par tools/make_font.py)
tests/host/           tests hote (mock libnds)
tools/                png2icon.py, make_font.py
```
