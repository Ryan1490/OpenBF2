# OpenBF2Enhanced

Battlefield 2 sur un moteur reconstruit, avec des bots plus malins, des ombres du soleil, une météo, un nouveau menu et de nombreuses
corrections. [English version](README.md)

C'est mon fork de [B2BF/OpenBF2](https://github.com/B2BF/OpenBF2), construit sur [la version de kr4uzi](https://github.com/kr4uzi/OpenBF2),
qui a apporté le client 64 bits. Il est développé en pensant au mod AIX_Extended. Il faut ton propre exemplaire de Battlefield 2 1.50 :
aucun fichier du jeu ni du mod n'est stocké ici.

**Voir mon travail :** [tous mes commits](https://github.com/Ryan1490/OpenBF2/commits/OpenBF2Enhanced-test/?author=Ryan1490) ·
[tout ce qui a changé](https://github.com/Ryan1490/OpenBF2/compare/main...OpenBF2Enhanced-test) ·
[mes pull requests](https://github.com/pulls?q=is%3Apr+author%3ARyan1490) ·
[détails techniques, en anglais](../ENHANCED.md)

> `OpenBF2Enhanced-test` est la branche en test, affichée par défaut. Les nouveautés sont encore en cours d'essai et de correction.

## Bots

- Nouveau cerveau des soldats et des escouades : couverts, positions tenues, équipages, transport à la demande (désactivé par défaut) ([guide](../docs/bot-brain.md))
- Navmesh fabriqué par le moteur pour les soldats et les véhicules, rangé avec chaque carte, avec des outils dans l'éditeur (désactivé par défaut) ([guide](../docs/navmesh.md))
- Combat : anticipation de la visée, conditions de tir, passes d'attaque au sol, leurres, apparition dans les véhicules ([commit](https://github.com/Ryan1490/OpenBF2/commit/0f22807549))
- Hélicoptères : pilotage qui anticipe le relief, rôles, atterrissages, réparations ([commit](https://github.com/Ryan1490/OpenBF2/commit/87408e4262))
- Les bots disent les messages vocaux automatiques ([guide](../docs/bot-auto-voices.md))
- Tourelles automatiques de Battlefield 2142 (autoControllers) ([commit](https://github.com/Ryan1490/OpenBF2/commit/ad327f2d8d))
- Tourelles automatiques qui abattent les projectiles ([commit](https://github.com/Ryan1490/OpenBF2/commit/12110cf294))

## Graphismes

- Ombres du soleil sur toute la carte, arbres et bâtiments compris ([guide](../docs/sun-shadows.md))
- Météo en pleine partie : pluie, neige, orages, nuages et vent ([guide](../docs/weather.md))
- Shaders propres au moteur pour les bâtiments, les véhicules, les soldats et le sol ([guide](../docs/engine-shaders.md))
- Image plus stable : moins de scintillement, changements de détail plus doux ([guide](../docs/steady-image.md))
- Réglages graphiques en jeu, avec des préréglages d'Origine à Ultra ([guide](../docs/graphics-settings.md))
- Avions rapides et balles traçantes plongeantes affichés sans à-coups ([commit](https://github.com/Ryan1490/OpenBF2/commit/318b779a71))

## Menu et interface

- Nouveaux menu principal, pause, chargement et fin de manche à la place du Flash ([guide](../docs/modern-menu.md))
- Règles de partie : nombre et niveau des bots, véhicules, régénération, liste de cartes ([guide](../docs/match-rules.md))
- Solo et Multijoueur sur des pages séparées, de 1024 × 768 au 32:9 ([commit](https://github.com/Ryan1490/OpenBF2/commit/eb82ce0575))
- Page d'apparition : composer son kit, voir le lieu ou un coéquipier avant d'entrer ; les bots choisissent aussi leurs armes ([guide](../docs/kits.md))
- Fiche de carte, photos et minicarte faites par le jeu ([guide](../docs/maps.md))
- Commandes : viser en maintenant, bascules, souris brute, parachute sur la touche de saut ([guide](../docs/controls.md))
- Pointeur du HUD affiché à chaque image ([guide](../docs/hud-pointer.md))
- Un HUD prévu pour un format d'écran s'adapte à celui utilisé ([commit](https://github.com/Ryan1490/OpenBF2/commit/7c89b237be))
- Zones de capture propres aux véhicules et aux bots, et zones en boîte ([guide](../docs/capture-zones.md))

## Son et radio

- Quand le mod active le mixage, les combats proches font taire la faune et les abris atténuent le vent ([commit](https://github.com/Ryan1490/OpenBF2/commit/eed5cb065e))
- Chaque son peut avoir sa place dans le mixage ; les annonces d'ennemis ont leur volume et se répètent moins ([guide](../docs/sound-controls.md))
- Les soldats peuvent faire un geste en vue extérieure quand ils parlent ([guide](../docs/radio-emotes.md))
- Depuis un véhicule fermé, on entend les soldats du dehors à la radio (en option) ([guide](../docs/closed-vehicle-radio.md))
- L'effet Doppler est de retour ([commit](https://github.com/Ryan1490/OpenBF2/commit/4ea2051a62))
- Le vent s'éteint en fondu au lieu d'être coupé ([commit](https://github.com/Ryan1490/OpenBF2/commit/a4f2d6b400))
- On n'entend plus la radio de l'ennemi ([commit](https://github.com/Ryan1490/OpenBF2/commit/078fda2738))
- Le joueur entend sa propre voix sans l'effet radio ([commit](https://github.com/Ryan1490/OpenBF2/commit/ee709eaaa9))
- Les trains d'atterrissage jouent leur son ([commit](https://github.com/Ryan1490/OpenBF2/commit/648288a2fb))

## Véhicules et projectiles

- Régénération des soldats et des véhicules, en option ([guide](../docs/armor-regeneration.md))
- Épaves avec leur propre physique, débris qui gardent l'élan du véhicule ([commit](https://github.com/Ryan1490/OpenBF2/commit/66ab9413ba))
- Projectiles destructibles ([commit](https://github.com/Ryan1490/OpenBF2/commit/1090437d6b))
- Contact des grenades retravaillé ([commit](https://github.com/Ryan1490/OpenBF2/commit/a6ff32b169))
- Les explosions prennent aussi le son du véhicule ou du sol voisin ([guide](../docs/secondary-material-effect.md))
- Tourelles qui gardent leur cap quand la caisse tourne (Battlefield 2142) ([commit](https://github.com/Ryan1490/OpenBF2/commit/09456b537d))
- Un gros impact ne saute plus les effets de destruction ([commit](https://github.com/Ryan1490/OpenBF2/commit/2b508dc6ce))
- Les soldats de certains postes ouverts peuvent être touchés ([commit](https://github.com/Ryan1490/OpenBF2/commit/769870310c))
- Les roues et les chenilles ne tournent plus trop vite ([commit](https://github.com/Ryan1490/OpenBF2/commit/93d8f12e87))

## Performances et chargement

- Chargement des cartes plus rapide, shaders et textures préparés d'avance ([guide](../docs/loading.md))
- Le shader du terrain est compilé une fois, plus à chaque chargement ([commit](https://github.com/Ryan1490/OpenBF2/commit/c5fc0bee54))
- Parties locales : le pas de simulation est réparti sur plusieurs images, contre les à-coups ([guide](../docs/split-step.md))
- Poses des soldats et tests de visibilité partagés entre les cœurs du processeur ([guide](../docs/jobs.md))
- Nuages de gaz : une seule recherche par image pour tous les joueurs ([commit](https://github.com/Ryan1490/OpenBF2/commit/483608ce18))
- Recherche plus rapide des couples de matériaux ([commit](https://github.com/Ryan1490/OpenBF2/commit/127856f7ad))
- Contrôles de régénération moins coûteux ([commit](https://github.com/Ryan1490/OpenBF2/commit/8c33bbd74a))

## Stabilité et sécurité

- Un client ne peut plus arrêter le serveur avec un événement falsifié ([commit](https://github.com/Ryan1490/OpenBF2/commit/47b06fb8ba))
- Le serveur contrôle lui-même les armes déverrouillées ([commit](https://github.com/Ryan1490/OpenBF2/commit/a0594ff281))
- Le jeu se ferme sans erreur ([commit](https://github.com/Ryan1490/OpenBF2/commit/c40f07071c))
- Protections contre les plantages dus aux bots ([commit](https://github.com/Ryan1490/OpenBF2/commit/c7b030f54c))
- Relancer une manche avec des tourelles automatiques ne plante plus ([commit](https://github.com/Ryan1490/OpenBF2/commit/2956238a77))
- Une position de bateau invalide ne fait plus planter le jeu ([commit](https://github.com/Ryan1490/OpenBF2/commit/82f9ebecfe))
- L'écriture réseau ne lit plus au-delà de sa source ([commit](https://github.com/Ryan1490/OpenBF2/commit/63c6f8eb27))
- Deux joueurs du même nom ne font plus planter le client ([commit](https://github.com/Ryan1490/OpenBF2/commit/9a3abc9c52))
- Réanimer un corps sans joueur ne fait plus planter ([commit](https://github.com/Ryan1490/OpenBF2/commit/f2d5ea5fe5))
- Les changements d'arme que le client ne peut pas suivre sont ignorés ([commit](https://github.com/Ryan1490/OpenBF2/commit/7f2c5e1732))
- Un kit porté n'est plus supprimé comme une épave ([commit](https://github.com/Ryan1490/OpenBF2/commit/5d6d79fa3f))
- Les scripts Python ne reçoivent plus d'objets détruits ([commit](https://github.com/Ryan1490/OpenBF2/commit/a1c9a9a4f0))
- Quitter une partie pendant qu'un son de véhicule joue ne fait plus planter ([commit](https://github.com/Ryan1490/OpenBF2/commit/7880620b1e))
- L'attente de la carte graphique est limitée ([commit](https://github.com/Ryan1490/OpenBF2/commit/15c3e0c0ee))
- Un shader qui ne compile pas n'est essayé qu'une fois ([commit](https://github.com/Ryan1490/OpenBF2/commit/ba730d66a8))
- Une texture impossible à ouvrir compte comme absente ([commit](https://github.com/Ryan1490/OpenBF2/commit/1e4802a514))
- Un écran qui se met en veille n'arrête plus le jeu ([commit](https://github.com/Ryan1490/OpenBF2/commit/13a0e80080))
- Les fichiers DirectX manquants sont signalés au démarrage ([commit](https://github.com/Ryan1490/OpenBF2/commit/57a7c5d21f))

## Autres corrections

- Les stratégies de bots d'une carte remplacent celles par défaut, comme dans le jeu d'origine ([commit](https://github.com/Ryan1490/OpenBF2/commit/4760dbc105))
- L'artillerie, le drone et le ravitaillement du commandant IA arrivent en partie locale ([commit](https://github.com/Ryan1490/OpenBF2/commit/98ea3d9224))
- États du commandant, des scores et des apparitions corrects sur le client ([commit](https://github.com/Ryan1490/OpenBF2/commit/b5043fe53e))
- Créer un kit ne fait plus planter un serveur 32 bits ([commit](https://github.com/Ryan1490/OpenBF2/commit/9778ec6781))
- Boussole du HUD dessinée comme dans le jeu d'origine ([commit](https://github.com/Ryan1490/OpenBF2/commit/392af109af))
- Les bots n'utilisent plus de valeurs jamais remplies ([commit](https://github.com/Ryan1490/OpenBF2/commit/38f83750f2))
- Les avions des bots ne tirent au canon que s'il est aligné sur la cible ([commit](https://github.com/Ryan1490/OpenBF2/commit/086ec40e42))
- Les bots vont jusqu'à l'arme fixe qu'ils réparent ([commit](https://github.com/Ryan1490/OpenBF2/commit/54596914e8))
- Les bots ne marchent plus sur un pont détruit ([commit](https://github.com/Ryan1490/OpenBF2/commit/fd7cd14b83))
- Les chemins des bots s'arrêtent à la zone de combat ([commit](https://github.com/Ryan1490/OpenBF2/commit/39e6a94aa7))
- Une fusée de proximité retire son projectile ([commit](https://github.com/Ryan1490/OpenBF2/commit/f7a7eb68b6))
- Apparition sur l'escouade à la bonne hauteur ([commit](https://github.com/Ryan1490/OpenBF2/commit/4b6c837258))
- Tourner sur place suit la souris ([commit](https://github.com/Ryan1490/OpenBF2/commit/02d727aea9))
- La direction du coup reste juste pendant qu'elle s'efface ([commit](https://github.com/Ryan1490/OpenBF2/commit/8c65157898))
- L'alerte de santé basse s'arrête à la réapparition ([commit](https://github.com/Ryan1490/OpenBF2/commit/ed3a95666a))
- Les effets de dégâts sont effacés à la réapparition ([commit](https://github.com/Ryan1490/OpenBF2/commit/935db50d98))
- Les réglages d'ombre d'une carte s'arrêtent avec elle ([commit](https://github.com/Ryan1490/OpenBF2/commit/f2668b6887))
- L'herbe n'est éclairée que par les lumières qui l'atteignent ([commit](https://github.com/Ryan1490/OpenBF2/commit/dcf344fb23))
- Fenêtre bien active après un clic ([commit](https://github.com/Ryan1490/OpenBF2/commit/c56cc83b7a))
- Une fenêtre réduite par Windows s'affiche en entier ([commit](https://github.com/Ryan1490/OpenBF2/commit/7d55966f69))

## Outils

- Moniteur de capture en jeu (F10) ([commit](https://github.com/Ryan1490/OpenBF2/commit/9ef3ed7c50))
- Captures du son ([commit](https://github.com/Ryan1490/OpenBF2/commit/560b42a9dd))
- Journal de chaque tir d'un bot ([commit](https://github.com/Ryan1490/OpenBF2/commit/d711de192b))
- Banc d'essai des bots sur serveur dédié ([commit](https://github.com/Ryan1490/OpenBF2/commit/3443b97e33))
- Mesures du temps d'une image ([guide](../docs/render-measure.md))

## Compiler et lancer

En anglais : [premiers pas](../docs/getting-started.md) · [compilation](../docs/building.md) · [documentation](../docs/README.md) ·
[README d'origine d'OpenBF2](../README.md)

## Remerciements

[B2BF/OpenBF2](https://github.com/B2BF/OpenBF2) et ses contributeurs, [kr4uzi](https://github.com/kr4uzi/OpenBF2) pour le client
64 bits et les modules, [AndreasLauvhjell](https://github.com/AndreasLauvhjell/OpenBF2CE) et
[emilekm](https://github.com/emilekm/OpenBF2) pour des corrections reprises ici, à leur nom dans les commits.

Licence : [GPL-3.0](../LICENSE).
