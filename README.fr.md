<div align="center">

[English](README.md) · [Deutsch](README.de.md) · [Español](README.es.md) · **Français** · [Polski](README.pl.md) · [Português (Brasil)](README.pt.md) · [Українська](README.uk.md)

# SWGB Modern

**Jouez à Star Wars: Galactic Battlegrounds sur les Windows et Linux actuels, en écran large, à 60 fps, avec un texte net et un zoom.**

[![Release](https://img.shields.io/github/v/release/kosherclerk/swgb-modern)](../../releases/latest)
[![Downloads](https://img.shields.io/github/downloads/kosherclerk/swgb-modern/total)](../../releases)
[![License: MIT](https://img.shields.io/github/license/kosherclerk/swgb-modern)](LICENSE)

[Installation](#installation) · [Fonctionnalités](#fonctionnalités) · [Performances](#performances) · [Mods](#mods) · [Aide](#aide) · [Documentation](#documentation)

<img src="docs/img/enhanced.jpg" alt="Une mission de Clone Campaigns en écran large avec SWGB Modern" width="900">

</div>

<details>
<summary>Voir la même scène dans le jeu d'origine</summary>
<br>
<img src="docs/img/original.jpg" alt="La même mission dans la résolution d'origine de 800x600" width="900">
</details>

SWGB Modern fonctionne avec le jeu de base et Clone Campaigns, versions GOG ou Steam. Il vous faut votre propre exemplaire du jeu.

## Installation

1. Téléchargez `SWGBModern.exe` depuis la [dernière version](../../releases/latest). Sous Linux, téléchargez `SWGBModern-linux-x64` et rendez-le exécutable (`chmod +x SWGBModern-linux-x64`).
2. Lancez-le. Il trouve votre jeu automatiquement, mais vous pouvez aussi choisir le dossier vous-même.
3. Choisissez vos réglages et cliquez sur **JOUER**.

Il vous faut Windows 10 ou 11 en 64 bits, ou un Linux 64 bits. Sous Linux, le lanceur vous aide à [préparer Wine](docs/Linux.md). Le mod s'installe tout seul la première fois que vous cliquez sur « Jouer ». Lancez toujours le jeu depuis le lanceur, car il [contourne les problèmes](docs/HowItWorks.md#game-versions) de certaines versions. Si vous avez la version GOG et la version Steam, choisissez-en une dans la liste *Dossier du jeu*. Chacune garde ses propres réglages.

Le mod ne fait qu'ajouter des fichiers et ne modifie jamais ceux du jeu. Si vous utilisez déjà un autre `ddraw.dll` ou `dsound.dll`, une copie en est gardée. Pour retirer le mod, cliquez sur *Désinstaller* dans le lanceur.

<details>
<summary>Voir le lanceur</summary>
<br>
<img src="docs/img/launcher.png" alt="L'onglet « Affichage » du lanceur (en anglais)" width="700">
</details>

## Fonctionnalités

| | Jeu d'origine sur un Windows actuel | Avec SWGB Modern |
|---|---|---|
| **Affichage** | 4:3 seulement, jusqu'à 1280×1024 | Écran large, sans bordure ou fenêtré |
| **Images par seconde** | 10–20 fps | Jusqu'à 60 fps à la même vitesse de jeu |
| **Processeur** | Un cœur toujours à 100 % | Presque rien dans les menus, quelques pour cent en bataille |
| **Curseurs de volume** | Changent le volume de Windows | Ne changent que le volume du jeu |
| **Alt+Tab** | Mauvaises couleurs et plantages | Fonctionne, et peut mettre le jeu en pause |

### Graphismes
- **Vrai écran large**, avec un panneau de commande refait pour l'écran plus large.
- **Texte HD** redessiné à la résolution de votre écran.
- **Brouillard de guerre lissé** au lieu du motif en damier d'origine.
- **Zoom** de 200 % à 60 %, avec la molette de la souris ou le clavier. L'interface garde la même taille.
- **Grande interface en 1440p et 4K.** Agrandissez seulement le panneau et gardez la vue large sur la carte.
- **Défilement fluide** à 60 fps, ou jusqu'à 165 fps sur les écrans plus rapides.
- **Cinq filtres d'agrandissement**, du pixel exact au lissé. Le mod choisit le meilleur pour votre écran.
- **Six moteurs de rendu :** Direct3D 10.1, 11 et 12, Vulkan, OpenGL et logiciel. Si l'un d'eux ne fonctionne pas sur votre PC, le mod passe à un autre.

<img src="docs/img/detail.jpg" alt="À gauche : texte d'origine et brouillard en damier. À droite : texte HD et brouillard lissé" width="800">

<details>
<summary>Voir le jeu en zoom arrière</summary>
<br>
<img src="docs/img/zoom.jpg" alt="La même mission en zoom arrière, avec le panneau à sa taille normale" width="900">
</details>

Vous préférez l'aspect d'origine ? Choisissez le profil *Fidèle* pour n'avoir que les correctifs de compatibilité, ou *Amélioré* pour activer les améliorations visuelles. Chaque option peut être modifiée séparément.

Vous voulez garder le jeu ou Expanding Fronts exactement tel quel, mais avec une meilleure image ? Choisissez *L'image seulement* dans l'onglet « Jouer ». Le mod se contente alors d'afficher le jeu sur votre écran. Ce choix se fait séparément pour chaque version.

### Son et confort
- Nouveau moteur audio avec un meilleur son. Il suit le périphérique audio par défaut de Windows.
- La souris reste dans le jeu, pendant les batailles et dans les menus. Alt+Tab ou la touche Windows la libère.
- Les vidéos d'introduction fonctionnent de nouveau. Si l'ancien codec manque dans Windows, le lanceur peut les convertir pour vous.
- Sauvegarde automatique des parties en solo, et copies quand vous sauvegardez par-dessus une partie existante.
- Lanceur en français, allemand, anglais, espagnol, polonais, portugais et ukrainien.
- Éditeur de raccourcis clavier dans le lanceur.
- Vérification multijoueur qui repère les fichiers différents avant qu'ils ne désynchronisent la partie.
- Choisissez quelle partie de la carte vous voyez, la même sur tous les écrans. En multijoueur, vous pouvez donner la même vue à tous, pour qu'un écran plus grand ne soit pas un avantage.
- Ordres plus rapides en multijoueur : les unités réagissent en 0,1 seconde environ au lieu de 0,4.
- Mode mémoire de 4 Go en option.
- Gestionnaire de mods intégré, compatible avec Expanding Fronts.

### Stabilité
- Si un pilote graphique fait planter le jeu à répétition, le mod passe à un autre moteur de rendu.
- Le jeu n'est modifié qu'en mémoire. Les joueurs avec et sans le mod peuvent jouer ensemble.
- Correction de deux bugs qui pouvaient désynchroniser les parties en réseau, l'un avec les Gungans et l'autre dans Expanding Fronts.
- Correction d'un plantage d'Expanding Fronts quand un autre joueur rejoint votre partie.
- Les rapports de plantage restent sur votre PC. Rien n'est envoyé.

## Performances

La même mission en 4K, comparée à [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) 7.1, un wrapper populaire pour les vieux jeux DirectDraw. L'utilisation du processeur est celle d'un seul cœur.

| | Processeur dans les menus | Processeur en bataille | Processeur en défilement | Carte graphique | FPS en défilement |
|---|---:|---:|---:|---:|---:|
| cnc-ddraw | 100 % | 99 % | 98 % | 2 % | 9 |
| cnc-ddraw avec son limiteur de vitesse | 99 % | 35 % | 34 % | 2 % | 15 |
| **SWGB Modern**, aspect d'origine | **3 %** | **6 %** | **6 %** | 1 % | 16 |
| **SWGB Modern**, écran large à 60 fps | **2 %** | **9 %** | **17 %** | 2 % | **53** |
| **SWGB Modern**, toutes les améliorations | **1 %** | **12 %** | **21 %** | 3 % | **52** |

cnc-ddraw prend en charge des centaines de jeux et fonctionne aussi sur macOS et sur d'anciennes versions de Windows. SWGB Modern ne prend en charge que ce jeu, ce qui lui permet d'ajouter des choses impossibles pour un wrapper général. Voir la [comparaison complète](docs/Comparison.md) ou les [conditions de test](docs/Performance.md).

## Mods

Pour ajouter un mod, ouvrez l'onglet **Mods**, cliquez sur *Ajouter un mod...* et choisissez le dossier contenant ses fichiers. Si le mod est dans une archive, extrayez-la d'abord. Le mod apparaît ensuite dans la liste des versions que vous pouvez lancer.

Chaque mod a sa propre copie complète du jeu avec des parties sauvegardées séparées. Il ne peut donc abîmer ni votre jeu d'origine ni les autres mods. Une copie prend environ 0,8 Go, plus la taille du mod. Quand vous supprimez un mod, sa copie va dans la Corbeille.

Le lanceur vous prévient si un mod contient des fichiers endommagés ou faits pour Age of Empires II.

**Multijoueur :** tout le monde doit avoir le même *code des règles*, affiché dans l'onglet « Mods ». C'est une somme de contrôle des données des unités, de l'IA et des cartes. Si les codes sont différents, la partie se désynchronisera.

Pour Expanding Fronts, voir [sa propre page](docs/ExpandingFronts.md).

## Aide

- **Le jeu ne démarre pas.** Réessayez. Après deux plantages de suite, le mod passe à un autre moteur de rendu. Vous pouvez aussi en choisir un vous-même dans l'onglet « Affichage ».
- **Le mod ne s'installe pas.** Si le jeu se trouve dans `Program Files`, lancez une fois le lanceur en tant qu'administrateur.
- **Les parties en LAN ou par IP ne fonctionnent pas.** Activez DirectPlay dans l'onglet « Correctifs ».
- **Autre problème.** Activez le *diagnostic* dans l'onglet « Mises à jour » et appuyez sur **Ctrl+Maj+F12** quand le problème se produit. Joignez ensuite la capture à une [issue GitHub](../../issues).

Voir [Troubleshooting](docs/Troubleshooting.md) (en anglais) pour en savoir plus.

**Raccourcis :** Alt+Entrée passe du plein écran à la fenêtre et inversement. La molette de la souris ou Ctrl+Plus et Ctrl+Moins règlent le zoom, s'il est activé, et Ctrl+Retour arrière revient à 100 %. N'importe quelle touche passe une vidéo d'introduction, et Échap les passe toutes.

## Documentation

Ces pages n'existent qu'en anglais.

| | |
|---|---|
| [Troubleshooting](docs/Troubleshooting.md) | Problèmes courants et comment signaler un bug |
| [Settings](docs/Settings.md) | Toutes les options de `SWGBModern.ini` |
| [Comparison](docs/Comparison.md) | Le mod comparé à cnc-ddraw, dgVoodoo2 et DDrawCompat |
| [Performance](docs/Performance.md) | Les mesures et comment les refaire |
| [Expanding Fronts](docs/ExpandingFronts.md) | Utiliser le mod avec Expanding Fronts |
| [Linux](docs/Linux.md) | Installation, avec les commandes de chaque distribution |
| [How the mod works](docs/HowItWorks.md) | Chaque fonctionnalité et comment elle est réalisée |
| [How multiplayer works](docs/Multiplayer.md) | Ordres plus rapides, messages perdus, même caméra pour tous et parties désynchronisées |
| [How the original game works](docs/GameEngine.md) | Ce que nous avons découvert sur le moteur : écrans, temps, multijoueur et bugs |
| [Rendering](docs/Rendering.md) | Comment une image passe du jeu à votre écran |
| [Color pipeline](docs/ColorPipeline.md) | Les formats d'image, les palettes et les fonctions de dessin du jeu |
| [Building and testing](docs/Development.md) | Pour les développeurs |
| [Contributing](CONTRIBUTING.md) | Comment aider le projet |
| [Security policy](SECURITY.md) | Comment signaler un problème de sécurité en privé |

## Licence

MIT, voir [LICENSE](LICENSE). SWGB Modern n'a aucun lien avec Lucasfilm, LucasArts, Disney, Ensemble Studios ou GOG. Il ne contient aucun fichier du jeu.
