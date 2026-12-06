# recorDS

Homebrew DS/DSi pour enregistrer de l'audio avec le micro de la console, ecouter
ses enregistrements et regler l'application. Interface tactile, 5 langues
(Francais, English, Espanol, Italiano, Deutsch).

## Fonctionnalites

- **Enregistrer** : un bouton REC ; pendant l'enregistrement, boutons
  **Pause/Reprendre** et **Arret**, avec chronometre et taille en direct.
- **Enregistrements** : liste des fichiers du dossier `/recorDS/recordings`,
  touchez un fichier pour l'ecouter (touchez a nouveau pour arreter),
  pagination si la liste est longue. La lecture est **streamee depuis la
  carte SD** : un enregistrement de plusieurs heures se ecoute en entier
  (position `mm:ss / mm:ss` affichee en direct).
- **Parametres** (sauvegardes dans `/recorDS/settings.cfg`) :
  - **Format** : WAV 8 bits ou WAV 16 bits ;
  - **Qualite** : bas (8000 Hz), moyen (16000 Hz), haut (22050 Hz) ;
  - **Nom par defaut** : `record N` automatique (compteur persistant), ou
    demande du nom en fin d'enregistrement (clavier tactile AZERTY/QWERTY
    selon la langue, avec Maj / Effacer / Espace / OK / Annuler) ;
  - **Langue** : Francais, English, Espanol, Italiano, Deutsch.

## Limites a connaitre

- Les enregistrements sont des **WAV PCM mono**. La DS ne dispose pas de la
  puissance CPU (ni de la memoire) necessaire pour encoder du MP3 ou du
  M4A/AAC en temps reel. Convertissez sur PC si besoin :
  `ffmpeg -i "record 1.wav" -b:a 192k "record 1.mp3"`
- La qualite "haut" (22050 Hz) est la limite raisonnable du micro de la DS.
- La police console de libnds est ASCII : les textes n'utilisent pas
  d'accents.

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
```

## Structure

```
Makefile              build devkitARM (cible recorDS.nds)
icon.bmp              icone 32x32 8bpp du menu DS
source/main.c         machine a etats et ecrans tactiles
source/recorder.c     micro -> WAV streame (double buffer + flush SD)
source/player.c       lecture WAV en streaming (double buffer SD, duree illimitee)
source/settings.c     parametres persistants
source/i18n.c         textes en 5 langues
source/keyboard.c     claviers AZERTY / QWERTY
source/ui.c           consoles haut/bas + boutons tactiles
tests/host/           tests hote (mock libnds)
```
