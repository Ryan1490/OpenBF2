# OpenBF2 : manuel pour les mods

OpenBF2 fait tourner Battlefield 2 et corrige ses défauts. Tout le reste, il l'ajoute seulement si le mod le demande. **Sans une ligne du mod, c'est le jeu de 2005** : ses menus, son interface, ses bots, son son, son image.

## Installer

**Copiez le dossier `OpenBF2` dans celui de votre mod**, à côté de `Init.con`. C'est tout : aucun fichier du mod n'est à changer. Pour l'enlever, supprimez ce dossier.

| Dans `<mod>\OpenBF2` | Contenu |
|---|---|
| `openbf2.con` | Les fonctions, une ligne chacune : pages, HUD, kits, escouades, commandant, image, météo |
| `Bots.ai` | Les bots, lu après `ai\AIDefault.ai` du mod |
| `Sound.con` | Le son, lu après `Settings\Sound.con` |
| `GameLogic.con` | Les soins, lu après `GameLogicInit.con` |
| `Objects_server.zip` | Moyens du commandant, caméras, visions : le contenu du dossier `Objects` |
| `Menu_server.zip` | Pages, HUD, accessoires et kits : le contenu du dossier `Menu` |

Le jeu d'origine n'ouvre jamais ce dossier : un seul mod sert pour les deux. Retirez un fichier et ce dont il parle disparaît : sans `Bots.ai`, les bots restent ceux du jeu. Vous pouvez ajouter `Objects_client.zip`, `Menu_client.zip`, `Common_server.zip` ou `Common_client.zip` pour vos propres images et modèles. Un fichier que le mod a déjà passe avant celui de ces archives.

**Pour jouer en ligne, faites-en un mod à part plutôt que de modifier `bf2`.** Un serveur dont le mod a ses fichiers `std_archive.md5` et `bst_archive.md5`, comme `bf2`, compare les fichiers de chaque joueur aux siens et refuse les autres : c'est ainsi depuis 2005. Un mod sans ces fichiers n'est pas contrôlé. C'est aussi la condition pour voir nos effets d'image : à un mod qui a `std_archive_mod.md5`, comme `bf2`, le moteur n'ajoute aucune de ses archives. Le HUD, les pages et les bots y marchent ; le verre et la visière du HUD, les visions, l'étourdissement, la météo et les ombres de contact y restent éteints, et `OpenBF2` le dit au démarrage. Copiez donc `bf2` sous un autre nom et supprimez les fichiers `.md5` de la copie.

**Si votre mod a déjà une de ces lignes**, gardez la vôtre et retirez la nôtre du dossier `OpenBF2` : c'est la dernière lue qui compte.

**Avant ce dossier**, les mêmes fichiers se posaient un peu partout (`openbf2.con`, `ai\AIDefault_openbf2.ai`…) avec une ligne `run` ou `mountArchive` pour chacun. Un mod installé ainsi marche toujours. Pour passer au dossier : retirez ces lignes et ces fichiers, puis copiez `OpenBF2`. Au premier lancement, `OpenBF2.log` à côté de `BF2.exe` dit ce qui est en place et ce qui est mal écrit.

## Pas de ligne, 0 ou 1

| Dans le mod | Résultat |
|---|---|
| Pas de ligne | La fonction n'existe pas. À la création de partie, son réglage est grisé et dit quelle ligne manque |
| `0` (`Legacy` pour les bots) | Proposée, éteinte au départ : celui qui crée la partie peut l'allumer |
| `1` ou un nombre (`Advanced` pour les bots) | Allumée au départ : celui qui crée la partie peut l'éteindre |

Ces lignes se lisent dans les fichiers, pas dans la console d'une partie en cours.

**Pour une seule carte** : les mêmes lignes dans l'`Init.con` de la carte. Elles passent après celles du mod et s'oublient à la fin de la carte.

**Serveur dédié** : son fichier de réglages peut éteindre ou changer ce que le mod propose, jamais ajouter ce qu'il n'a pas.

## openbf2.con

@FONCTIONS@

**Ce dont une ligne a besoin.** La plupart vivent seules : un mod peut prendre notre écran d'apparition et garder son propre menu. Les autres se voient à travers une page :

- `pages.squad`, `pages.arsenal`, `pages.command` et les trois lignes `spawn.` s'ouvrent depuis `openbf2.pages.spawn` ;
- `pages.career` s'ouvre depuis `openbf2.pages.menu` ;
- `squads.nameAgain`, `squads.idleLeader`, `squads.cameras` et `squads.records` se voient sur `openbf2.pages.squad` ;
- `command.plans`, `command.sky` et `command.cameras` se voient sur `openbf2.pages.command` ;
- `command.linkRange` complète `openbf2.command.range` ;
- `kits.bots` choisit parmi ce que donnent `openbf2.kits.mixing` ou `openbf2.kits.accessories` ;
- `kits.unlocks 2` suit la carrière, donc `openbf2.pages.career`.

S'il en manque une, `OpenBF2.log` dit laquelle.

**Les options du joueur.** Deux lignes de plus, seulement dans `openbf2.con` :

| Ligne | Ce qu'elle change |
|---|---|
| `openbf2.options.start card.grid 1` | La valeur d'une option pour qui n'y a pas touché. Le joueur garde la main |
| `openbf2.options.presets shadows.size 1024 1024 2048 2048 4096` | Ce que valent Origine, Bas, Moyen, Haut et Ultra pour ce réglage dans ce mod ; `-` seul : les préréglages n'y touchent plus |

Le nom d'une option est celui de `OpenBF2Graphics.txt`, dans le profil d'un joueur ; un nom faux est signalé avec ceux qui lui ressemblent. Une option qui a sa propre ligne, comme `openbf2.hud.fitScreen`, se règle par elle.

## Les bots

Dans `OpenBF2\Bots.ai` :

| Ligne | Ce qu'elle apporte |
|---|---|
| `aiSettings.navigationSystem` | Nos déplacements, sur un maillage calculé une fois par carte |
| `aiSettings.squadSystem` | Des escouades qui avancent et se couvrent ensemble |
| `aiSettings.botSystem` | Bot Brain : combat, couverture, cinq niveaux |
| `aiSettings.commanderSystem` | Un commandant qui donne des ordres et se sert de ses moyens |
| `aiSettings.flightSystem` | Hélicoptères et avions : passes d'attaque, altitude, retour à la base |
| `aiSettings.vehicleSystem` | Bateaux pour traverser l'eau, attente des passagers, tourelles |
| `aiSettings.setVehicleSpawnWeight` | Apparition des bots dans les véhicules : 0 jamais, 0.1 parfois, 1 autant qu'aux drapeaux |
| `aiSettings.spawnWaves` | Retour des bots par vagues, en secondes ; 0 : un par un |

`Legacy` ou `Advanced`, comme expliqué plus haut.

## Les moyens du commandant

Ils se déclarent comme l'artillerie du jeu : des gabarits dans `Objects\Weapons\common\RemoteControlledObjects`. `OpenBF2\Objects_server.zip` en contient trois lots :

- `Weapons\ZZ_OpenBF2\Commander.con` : ce que le commandant peut régler sur les cinq moyens d'origine (nombre d'obus, rayon, durée du drone…). Pour le satellite : un passage, un aller-retour ou une bande, sa vitesse, son sens, et qui voit ce qu'il trouve. Les dossiers sont lus dans l'ordre alphabétique : celui-ci passe après tous ceux qui créent ces objets ;
- `Weapons\ZZ_OpenBF2\Bots.ai` : ce que les bots font des charges, mines, grenades aveuglantes, gaz lacrymogène, jumelles, grappins et tyroliennes, pour lesquels le jeu d'origine n'a aucune ligne. Il compte avec `aiSettings.botSystem Advanced`. Les noms sont ceux du jeu et de son extension : mettez ceux de votre mod à la place. Une ligne sur un objet que votre mod n'a pas ne change rien.
- `JammerControlObject` : un drone brouilleur. Au choix du commandant : aveugler (un trou dans les cartes des ennemis), protéger (leurs missiles ne trouvent rien) ou tromper (de faux hommes sur leurs cartes). Un cercle violet, orange ou vert d'eau selon l'effet. Un missile déjà parti perd sa cible dès qu'elle est dans un cercle qui protège, et file tout droit ;
- `ParadropControlObject` : un lieu d'apparition en parachute.

Pour en ajouter un, un `.con` et un `.tweak` :

```
rem MissileControlObject.con
ObjectTemplate.create CommanderAsset MissileControlObject
ObjectTemplate.rcType RCStrike
include MissileControlObject.tweak

rem MissileControlObject.tweak
ObjectTemplate.activeSafe CommanderAsset MissileControlObject
ObjectTemplate.asset.name "Missile de croisière"
ObjectTemplate.asset.post RCSatellite
ObjectTemplate.asset.projectile mon_missile
ObjectTemplate.asset.reloadTime 300
```

La classe `CommanderAsset` n'existe que dans OpenBF2. Le jeu d'origine passe ces lignes, et un joueur qui n'a pas votre fichier reste d'accord avec les autres sur tout le reste : le moyen appartient au serveur.

| `ObjectTemplate.rcType` | Effet |
|---|---|
| `RCStrike` | Fait tomber un projectile du mod |
| `RCDrop` | Largue un objet du mod en parachute |
| `RCRecon` | Un autre drone d'observation |
| `RCJammer` | Un drone brouilleur |
| `RCParadrop` | Un lieu d'apparition en parachute |
| `RCGunship` | Un avion qui tourne autour d'un lieu et tire |

**Le bâtiment dont il dépend** : `ObjectTemplate.addTemplate MissileControlObject` dans le gabarit d'un bâtiment, comme l'artillerie ; ou `ObjectTemplate.asset.post RCUav`, `RCSatellite`, `RCArtillery` pour la remorque, l'antenne et les canons du jeu ; ou `none`. Bâtiment détruit, moyen perdu.

Toutes les lignes `ObjectTemplate.asset.*` : `docs/command-assets.md` du dépôt.

**Véhicules largués**, par carte, dans son `Init.con` : voir « Vehicles » dans la même fiche.

## Météo, soins, son

- **Météo** : `openbf2.weather.mode original` dans `openbf2.con` la propose sans rien changer. Une carte peut avoir la sienne dans `openbf2_weather.con`, à côté de son `Init.con` (`docs/weather.md`).
- **Soins** : `ObjectTemplate.armor.regenEnabled 1` dans le gabarit d'un soldat ou d'un véhicule (`docs/armor-regeneration.md`).
- **Son** : `OpenBF2\Sound.con` allume notre mixage ; murs et résonance se coupent un par un.
- **Fond sonore et musique du déploiement** : ce qu'on entend, mort, pendant qu'on choisit où revenir. Ils se règlent carte par carte dans son `Init.con`, ou pour toutes dans `OpenBF2\GameLogic.con` ; dès qu'une carte dit ce qui est joué, elle n'a plus que ses lignes (`docs/music.md`) :

```
rem                           fichier, ou plusieurs avec des virgules    volume    secondes jusqu'au suivant
openbf2.deployAmbience.loop   sound/port.ogg                             0.6
openbf2.deployAmbience.far    sound/loin1.ogg,sound/loin2.ogg            0.5       5 14
openbf2.deployAmbience.battle 20

rem                                  musique : l'un après l'autre, puis on recommence
openbf2.deployAmbience.music         sound/attente1.ogg,sound/attente2.ogg   0.7
rem                                  secondes : entrée, sortie, enchaînement d'un morceau dans le suivant
openbf2.deployAmbience.musicFade     3 2 4
openbf2.deployAmbience.musicDelay    1
openbf2.deployAmbience.musicResume   1
openbf2.deployAmbience.musicOrder    list
```

  `loop` tourne en continu (4 au plus), `far` revient de temps en temps, d'un côté ou de l'autre (8 au plus), `fade 1.5 0.8` règle leur entrée et leur sortie, `battle` dit ce qu'il reste du bruit des combats en pour cent (sans cette ligne : rien à côté de `loop` et `far`, tout sous une musique seule), `none` : cette carte n'en a pas. Sans aucune ligne, on entend les combats au loin, comme avant.
  `music` : 8 morceaux au plus ; un seul s'enchaîne avec lui-même, sans coupure. `musicDelay` : secondes d'attente avant qu'elle commence. `musicResume 1` : elle reprend où elle en était à la mort suivante, `0` depuis le début. `musicOrder` : `list` ou `random`. Les réglages (`fade`, `musicFade`, `musicDelay`, `musicResume`, `musicOrder`) écrits dans `OpenBF2\GameLogic.con` valent pour toutes les cartes : il ne reste alors qu'une ligne `music` par carte. Le volume suit celui de la musique du joueur et l'option « Musique des pages ».

## DirectX 12

Le joueur choisit son rendu dans les options ; votre mod n'a rien à faire, ses shaders `.fx` et `.fxh` sont traduits tout seuls.

- **Les surfaces superposées ne clignotent plus au loin.** Une profondeur logarithmique (`#define LOG_DEPTH` dans `SettingsDefines.fxh`) n'est alors plus écrite : elle ne sert plus et coûte cher. En Direct3D 9, elle reste.
- **Deux lignes** pour le `Settings\Usersettings.con` de votre mod : `SettingsManager.boolSet GSReversedDepth 0` revient à la profondeur de Direct3D 9, si un de vos shaders s'affiche mal ; `SettingsManager.boolSet GSShadersAtMenu 0` ne prépare pas les shaders pendant que le joueur est au menu.
- Écrire un shader, ou comprendre pourquoi l'un d'eux s'affiche autrement : `docs/direct3d-12.md`.

## Effets

Fumée, feu, étincelles et poussière acceptent de nouvelles lignes, sur les mêmes gabarits qu'en 2005 : `ObjectTemplate.fx...` sur un `SpriteParticleSystem`. `openbf2.effects.lines 1` les allume. Le jeu d'origine dit qu'il ne les connaît pas et continue : un seul jeu de fichiers sert aux deux.

| Ligne | Ce que cela donne |
|---|---|
| `fx.burst 0 45` | 45 d'un coup au début de l'effet. Plusieurs lignes, plusieurs salves ; avec `emitFrequency 0`, rien d'autre ne naît |
| `fx.shape cone 38 0.9` | D'où elles partent : `cone`, `ring` (anneau), `disc`, `line`, ou `camera`, autour de l'œil du joueur |
| `fx.perMetre 1.5` | Tant par mètre parcouru : plus de trous derrière ce qui va vite |
| `fx.fromGround 4` | Elles naissent au sol sous la source, jusqu'à 4 m de haut : la poussière que soulève un canon, le souffle d'un rotor |
| `fx.turbulence 8 1.5`, `fx.vortex 0.8 2`, `fx.hugGround 0.9` | Des remous ; en tournant ; au ras du sol |
| `fx.walls 8` | Les murs les arrêtent, jusqu'à 8 m de la source |
| `fx.curve size 0/0.2 0.3/1 1/0` | Une courbe jusqu'à neuf points, `size` ou `opacity`, à la place des quatre nombres d'un graphe |
| `fx.groundColor 0.7` | La poussière prend la couleur du sol où elle se lève : un seul effet pour toutes les cartes |
| `fx.stretch 0.03` | Aussi longue que le chemin qu'elle fait en ce temps, et couchée dessus : étincelles, gouttes |
| `fx.temperature 2700 1100` | La couleur et l'éclat d'un corps chaud, en degrés |
| `fx.when dry` | Rien ne naît hors de ce moment : `dry` (sec), `wet` (sol mouillé), `rain` (pluie), `snow` (neige), `day`, `night`, `water` (sous l'eau), `air` |
| `fx.drive count speed 2 15 0 1` | La quantité suit la vitesse : rien à 2 m/s, tout à partir de 15. Aussi `size`, `opacity`, `speed`, `life`, selon `height`, `wind`, `rain`, `wet`, et selon ce qui porte l'effet : `engine` (régime), `heat` (canon), `damage` (dégâts), `ammo` (chargeur) |
| `fx.on hit e_poussiere 0.3` | Là où l'une retombe, un autre effet commence. Aussi `birth` (naissance) et `death` (fin). Marche aussi sur les débris maillés |
| `fx.beam 300 0.05` | Une seule image, de la source au premier obstacle : un laser, le faisceau d'une lampe, un câble |
| `fx.fromRay 300` | Elles naissent là où un tel rayon s'arrête : le point du laser |
| `fx.trail em_fumee` | Sur un `MeshParticleSystem` : chaque débris laisse cette fumée derrière lui, d'après son `fx.perMetre` |
| `fx.mark d_cratere 1.5` | Sur l'effet entier : il laisse ce `Decal` au sol, cratère ou suie |
| `fx.scale 0.3` | Sur un effet qui en contient un autre (`addTemplate e_mon_obus`) : le même en plus petit ou en plus grand, avec ses vitesses, ses durées, ses débris et ses lampes. Une grenade à partir d'un obus |

**En DirectX 12**, la carte graphique en fait plus, et les autres rendus ignorent ces lignes : `fx.decor 1` et `fx.count 20` font des mottes et des étincelles par milliers, `fx.solid` et `fx.rest` disent comment elles sont ; `fx.lit`, `fx.reliefMap`, `fx.motionMap` et `fx.softEdge` donnent à la fumée de la lumière et de l'ombre, du mouvement et des bords doux. Ce qui cache quelqu'un le cache pareil dans tous les rendus : `fx.decor` n'est pas pour une fumée qui couvre.

- **Un traceur** peut emporter n'importe quel effet : `ObjectTemplate.tracer.effect e_mon_traceur` sur le projectile. `tracer.visibleFrom 30` ne le montre qu'à 30 m du canon, `tracer.burn 2.5` l'éteint après 2,5 s, `tracer.ricochet 0.3 e_ricochet` le fait rebondir trois fois sur dix quand il touche à plat.
- **Un traceur lumineux** : `ObjectTemplate.activeSafe Particle p_tracer_y`, puis `ObjectTemplate.tracer.color 1/0.62/0.22` : toutes les balles qui portent ce traceur deviennent un trait de lumière, du canon
  jusqu'à l'impact, et le tireur voit les siennes. `tracer.width 6` en centimètres, `tracer.halo 13 0.8`, `tracer.glow 1 1` (sa lumière déborde dans l'image ; force, taille), `tracer.smoke 1.8 0.5 0.6` (filet de fumée d'un obus), `tracer.light 4` éclaire le sol au passage (Direct3D 12),
  `tracer.glance 0.35 22 0.45 1` le fait ricocher. Pour essayer sans arme : `openbf2.effects.tracer p_tracer_y <x/y/z> <x/y/z> 800 0.3`.
- **Un canon chaud fume** : `openbf2.effects.barrel e_ma_fumee 25 8` dans `openbf2.con`, après 25 tirs de suite et jusqu'à 8 secondes de repos, pour toutes les armes. Pour une seule : `ObjectTemplate.fx.play hot e_ma_fumee` sur elle.
- **Un effet à la place d'un autre, partout** : `openbf2.effects.replace e_ancien e_nouveau` dans `openbf2.con`. Aucune arme ni aucun véhicule à modifier, et le son de l'ancien reste. Avec `meshes` à la fin, ses débris restent aussi.
- **Pour en faire un** : dans une partie sur votre ordinateur, à la console, `openbf2.effects.load "D:/mes effets/obus.con"`, puis `openbf2.effects.play e_mon_obus 25 0 8` le joue à 25 mètres devant vous toutes les 8 secondes. Enregistrez le fichier : le suivant est comme il le dit. `openbf2.effects.speed 0.1` est un ralenti.
- Ce qui est mal écrit est dans `OpenBF2.log`, avec le fichier et la ligne.

Tout le détail : `docs/effects.md` du dépôt.

### Une fumée qui remplit la pièce

`openbf2.smoke.volume 1` dans `openbf2.con`, puis quelques lignes sur le projectile du fumigène, à la suite de ses lignes `smoke.` habituelles :

```
ObjectTemplate.activeSafe GenericProjectile mon_fumigene_Projectile
ObjectTemplate.smoke.radius 9
ObjectTemplate.smoke.growTime 4
ObjectTemplate.smoke.duration 18
ObjectTemplate.smoke.fadeTime 8
ObjectTemplate.smoke.volume 400
ObjectTemplate.smoke.clear 3.5
ObjectTemplate.smoke.hides 10/40
ObjectTemplate.smoke.blockLaserTarget 1
```

| Ligne | Ce qu'elle fait |
|---|---|
| `smoke.volume 400` | 400 m³ de fumée. Dehors, un dôme de 6 m de rayon ; dans une petite pièce, elle est pleine et la fumée sort par la porte |
| `smoke.clear 3.5` | À quelle distance on voit au cœur, en mètres : au-delà, il ne reste qu'un vingtième. On y distingue quelqu'un à 3 m environ |
| `smoke.heat -0.6` | De -1, froide : elle tombe des fenêtres, court au ras du sol et descend l'escalier, à 1, chaude : sous le plafond et par-dessus le toit |
| `smoke.color 0.8/0.8/0.8` | Sa couleur en pleine lumière |
| `smoke.hides 10/40` | En pour cent, ce qui reste visible derrière : en dessous de 10, caché ; en dessous de 40, une silhouette |
| `smoke.blockNames 1`, `smoke.blockNametags 0` | Elle masque les noms des ennemis, ceux des alliés |
| `smoke.blockLaserTarget 1`, `smoke.blockHeatTarget 1` | Elle arrête le laser et les missiles qu'il guide, ceux qui cherchent la chaleur |
| `smoke.blockThermal 1` | Même une vision thermique ne voit pas au travers |
| `smoke.blockSpotted`, `blockUAV`, `blockScan`, `blockRadar` | Marques des ennemis repérés, drone, balayage, radar : acceptées, sans effet pour l'instant |
| `smoke.holeBlast 4`, `smoke.holeShot 0.4` | Secondes pendant lesquelles un trou d'explosion ou de balle reste ouvert |
| `smoke.gas 1` | Un gaz : il n'agit que là où il est. `smoke.gasBlur 4` et `smoke.gasHold 2` : secondes de vue brouillée ; `smoke.gasDamage 2` : points de vie par seconde |

Pour l'essayer dans une partie locale : `openbf2.smoke.play mon_fumigene_Projectile 12` la pose 12 m devant toi. Les murs qui comptent sont ceux de la collision des bâtiments, celle des balles ; ce qui bouge, comme un véhicule, ne l'arrête pas.

L'ancien effet de fumée du projectile continue à se jouer : retire-le toi-même (`rem ObjectTemplate.addTemplate e_mon_ancienne_fumee`), sinon tu verras les deux.

**Les explosions cachent aussi.** `openbf2.effects.hide 1` dans `openbf2.con` : la poussière d'une explosion cache aux bots celui qui est derrière, et son nom aux joueurs, autant et aussi longtemps que ses particules. Pour un effet précis, sous son `EffectBundle` : `ObjectTemplate.fx.hides 0` (jamais), `1.5` (une fois et demie plus) ou `12/3/4` (une boule de 12 m, trois secondes, puis quatre pour disparaître).

**De la poussière qui remplit la pièce.** Avec `openbf2.smoke.volume 1` et `openbf2.effects.lines 1`, une explosion peut soulever une poussière qui se comporte comme la fumée : les murs l'arrêtent, elle sort par les fenêtres. Sous son `EffectBundle` :

```
ObjectTemplate.fx.cloud 420 0.7/1.2/6 0.1
ObjectTemplate.fx.cloudColor 0.76/0.68/0.56 0.35
```

420 m³ (60 pour une grenade, 1200 pour une bombe) : elle grandit en 0,7 s, reste 1,2 s, puis disparaît en 6 s ; 0.1 : à peine plus chaude que l'air. La seconde ligne donne sa couleur, et la part prise à la couleur du sol. Retirez les anciens nuages de poussière qu'elle remplace ; gardez les mottes, les étincelles et le flash.

## La lumière

Deux lignes dans `openbf2.con`, pour les joueurs en DirectX 12. En Direct3D 9, rien ne change.

| Ligne | Ce que ça donne |
|---|---|
| `openbf2.lamps.many 1` | Chaque `LightSource` éclaire ce qui l'entoure, autant qu'il y en a, et les murs arrêtent sa lumière. Celle qui a `affectingType 1`, l'éclair d'un tir ou d'un obus, s'éteint comme un feu au lieu de disparaître après deux images |
| `openbf2.lamps.bounce 1` | Les murs et le sol renvoient la lumière qu'ils reçoivent, avec leur couleur. Un objet sans lightmap s'assombrit à l'intérieur |

Rien à changer dans vos lampes : `attenuationRange2`, `color`, `lightType Spot` et `coneAngle1`, `coneAngle2` comptent comme avant. Une lampe avec `isDynamic 0` n'éclaire que ce qui bouge, car elle est déjà dans les lightmaps.

## Les menus

Nos pages remplacent les menus du mod si `openbf2.con` le dit. Tout se change dans `Menu\Pages\*.con` (dans `OpenBF2\Menu_server.zip`, le fichier `Pages\Mod.con` a des exemples) :

| Pour changer | Commande |
|---|---|
| Couleurs, polices, arrondis, animations | `pageBuilder.setColor`, `setFont`, `setCorners`, `setMotion` |
| Place, taille, image de fond d'un bloc | `placeBlock`, `sizeBlock`, `setBlockTexture`, `showBlock` |
| Un texte | `setText clé "texte" french` |
| Ce qui est listé, et dans quel ordre | `setList`, `addToList`, `removeFromList` |
| Une durée, un nombre, une icône, une touche | `setValue nom valeur` |

**L'aide.** Le bouton `?` des pages Escouade et Commandement explique chaque ordre et chaque moyen, avec un dessin animé et les réglages de votre serveur. Pour vos propres moyens, elle reprend leur nom, leur image et leur `.hint` ;
le reste se change comme tout texte : `help.asset.strike`, `help.asset.drop`, `help.order.attack`… Un dessin à vous : `Menu/Pages/help/<nom>.rml` et `.rcss`. Sans ce bouton : `pageBuilder.showBlock help 0`.

**Les drapeaux de la carte.** Une armée à vous a le sien si vous posez `Menu/Pages/images/flags/<armée>.png` : 128 × 128, transparent, le pied de la hampe au milieu de l'image. Sans lui, la carte prend son drapeau du tableau des scores.
Leur taille dépend de ce que vaut le point (base, tickets, chars et avions) : `map.flagSize`, `map.flagSmall`, `map.flagLarge`. Pour la petite carte du jeu : `Ingame\Flags\Icons\Minimap\<armée>\miniMap_CP` et `miniMap_CPBase`, comme dans Battlefield 2.

**Les noms de votre mod.** La carte range les véhicules d'après `vehicleHud.vehicleType` de leur `.tweak`, sinon d'après leur nom : `pageBuilder.addToList vehicles.named buggy=jeep`. Une armée à vous compte pour les médailles d'origine comme l'une des leurs : `pageBuilder.setValue career.army.ru mec`.

Tous les noms sont dans `ModernMenu\contents.con` à côté de `BF2.exe`. Dans la console du jeu : `pageBuilder.contents spawn` donne tout ce qui contient « spawn », `pageBuilder.list` les blocs de la page affichée, `pageBuilder.outline 1` les encadre.

**Remplacer un fichier entier** : une page, une feuille de style ou une image du même nom dans `Menu\Pages` (`Pages\home.rml`, `Pages\images\order_attack.png`…) prend la place de la nôtre. Les textes de `Pages\texts\french.txt` s'ajoutent aux nôtres : une traduction n'a pas besoin d'être complète.

## Le HUD

Le HUD de votre mod reste le sien. `hudBuilder` a gardé toutes ses lignes et en a gagné une soixantaine, à mettre dans les mêmes fichiers `HUD\HudSetup\*.con` : un morceau à la fois, sans rien refaire.

| Pour | Lignes |
|---|---|
| Afficher un calcul, une condition, une phrase avec des nombres | `setNodeShowIf "WeaponRounds < 8"`, `setNodeValue`, `setTextNodeText "{WeaponRounds} / {WeaponMagazines}"` |
| Créer ses variables, ses couleurs, ses événements | `createVariable`, `setVariableFrom`, `createColor`, `createEvent` |
| Coller aux bords sur tous les écrans, ou poser sur un équipier, un drapeau, une cible | `setNodeAnchor right bottom`, `setNodeAnchorTo Mate1` |
| Animer : arrivée, départ, coup reçu, rechargement, balancement | `createAnimation`, `addAnimationKey`, `playAnimationOn`, `setNodeEase`, `addNodeSway` |
| Fil des morts avec la silhouette de l'arme ; minicarte posée où on veut | `Kills`, `setKillTexts`, `setNodeMask`, `setMapNodePlace` |
| Drapeaux à soi dans le décor à la place de ceux du jeu ; le véhicule où monter ; les points gagnés ; la touche du joueur dans un texte | `setNametagShowIf`, `setNodeAnchorTo Flag1`, `Ride`, `ScoreGain`, `#PIUse#` |
| Dessiner sans image : anneaux, traits, courbes ; police `.ttf` nette à toutes les tailles | `createRingNode`, `createLineNode`, `createGraphNode`, `setTextNodeFont` |
| Écrire une fois, poser dix fois : jauges, sièges, équipiers, armes, drapeaux, le même HUD pour trois chars | `beginModel`, `createModelNode`, `createRepeatNode`, et `addModelValues` quand il faut plus de valeurs qu'une ligne n'en tient |
| Brouiller, dédoubler, courber un groupe | `setLayerNodeEffect` |
| Réagir quand il est touché : secousse, recul, fissure, sang au bord, gris | `openbf2.combat.hurts 1`, puis `setHitEffect Explosion Shake 1` ; et `setNodeFeel <élément> 1` sur ce qui doit bouger, avec tout ce qu'il contient : sans cette ligne, le HUD du mod reste immobile |
| Sons : à l'apparition, sur un événement, tant qu'une condition est vraie, plus aigu ou d'un côté | `setNodeSound`, `setNodeSoundOn`, `setNodeSoundWhen`, `setNodeSoundPitch`, `setNodeSoundPan` |
| Verre, lueur, gouttes, poussière ; d'autres teintes la nuit ou en alerte | `setHudLook glass` et `setHudEffect` (sur les éléments qui ont `setNodeFeel 1`), `addPalette` |
| Repères de l'escouade, contacts du radar, missile qui arrive | `openbf2.squads.marks 12`, `openbf2.combat.missiles 1`, puis `setNodeAnchorTo Mark1`, `Contact1`, `Missile` |
| Afficher sur un écran du cockpit, ou sur une partie de la coque | `setLayerNodeScreen`, `setLayerNodeZone` |

Aucune image, aucun son et aucune police ne sont dans le programme : tout vient des fichiers de votre mod. Un fichier absent est signalé dans `OpenBF2.log`, et l'élément ne s'affiche pas.

**Pour essayer** : `OpenBF2\Menu_server.zip` contient `HUD\HudSetup\OpenBF2\HudExamples.con`, quinze exemples commentés. Ajoutez à la fin de votre `HUD\HudSetup\HudSetupMain.con` :
`run "OpenBF2/HudExamples.con"`

Trois autres fichiers à côté : `HudGlass.con`, un HUD entier sur verre, à pied et à bord, sans une seule image, à prendre ou à changer (une touche passe du vôtre au sien) ; `HudAnimations.con`, une quarantaine de mouvements prêts à servir ; `HudGallery.con`, qui les montre tous sur une planche.

**Les touches** de ces fonctions n'ont pas de lettre au départ. Votre mod peut en proposer, le joueur garde la main : `openbf2.options.start hud.key.mark H`, `hud.key.turn`, `hud.key.page`, `hud.key.hide`, `vision.key.next`.

**Le jeu de 2005 saute ces lignes** si vous les mettez entre `if v_hud == 1` et `endIf`, comme le fait cet exemple.

**Une faute n'arrête plus le jeu** : la ligne est ignorée, et `OpenBF2.log` dit laquelle, pourquoi, et le nom que vous vouliez sans doute écrire.

**Dans la console**, pendant que vous travaillez : `hudBuilder.help` liste tout, `hudBuilder.variables ammo` les variables et leur valeur du moment, `hudBuilder.outline 1` encadre chaque élément avec son nom, `hudBuilder.record 20 essai` garde vingt secondes de partie et `hudBuilder.replay essai` les rejoue en boucle.

Le détail : `docs/hud-extended.md` du dépôt.

### Caméras, écrans, visions

- **Des caméras dans le décor et des écrans qui montrent ce qu'elles voient**, sur n'importe quel objet ou véhicule : `ObjectTemplate.camera.*` et `ObjectTemplate.screen.*`. Un exemple prêt à recopier, caméra destructible et caméra arrière d'un véhicule comprises : `Objects\Weapons\ZZ_OpenBF2\Cameras.con`. Tout : `docs/screens.md`.
- **Vision de nuit, thermique, mixte**, chacune sur sa touche, plusieurs par arme ou par siège, avec portée, batterie et transition : `ObjectTemplate.vision.*`. Laser et balises que seule la nuit montre : `infrared`. Exemple : `Objects\Weapons\ZZ_OpenBF2\Visions.con`. Tout : `docs/visions.md`.
- `openbf2.vision.darkness` dit à combien de mètres un bot sans lunettes voit la nuit ; avec des lunettes, il voit comme de jour.

## Secousses de la vue

`openbf2.feel.shake 1`, puis un composant sur ce qui secoue et un autre sur qui le ressent. Un objet sans composant garde la secousse d'origine ; un objet qui en a un n'utilise plus ni l'ancienne secousse ni l'ancien acouphène, et `explosionForce` ne fait plus que pousser.

| Composant | Sur | Lignes |
|---|---|---|
| `CameraShakeComp` | une arme (au tir), un projectile ou un véhicule (quand il explose) | `cameraShake.power 60`, `.radius 6 45`, `.time 0.25`, `.axes 1 1 0.6` ; véhicule : `.wreck 0.4`, part de la force quand son épave explose à son tour |
| `VehicleShakeComp` | un char qui roule, un avion qui passe | `vehicleShake.power 6`, `.radius 4 35`, `.speed 1 12`, `.frequency 10` |
| `CameraResponseComp` | un soldat, un véhicule, un siège | `cameraResponse.threshold 40`, `.hitThreshold 15`, `.explosion 1`, `.fire 1`, `.vehicle 1` |

- **Seuil** : ce qui arrive sous `threshold` ne se sent pas. Avec 40, un char ignore grenades et roquettes, sent un peu un obus de 60 et nettement une bombe de 120. `hitThreshold` vaut pour ce qui explose sur lui.
- **Un interrupteur dans chacun** : `.active 0`, comme si le composant n'était pas là. Pour que rien ne secoue du tout : `.active 1` et `.power 0`.
- **Pour régler** : `openbf2.feel.workshop 1` dans la console, ou dans `openbf2.con` le temps du travail. En partie locale, Options → Jeu a alors un titre Atelier : choisir ce qui a secoué la vue, bouger les curseurs, voir l'effet derrière la page, puis écrire les lignes dans `Documents\Battlefield 2\OpenBF2_shakes.con`. `openbf2.feel.try 120 20` en joue une de 120 à 20 m.

Le détail : `docs/camera-shake.md` du dépôt.

### Sonné, touché, sous le feu

`openbf2.feel.stun 1`, `openbf2.feel.hits 1` et `openbf2.feel.suppression 1`, chacun pour soi, puis un composant sur chaque objet :

| Composant | Sur | Lignes |
|---|---|---|
| `ExplosionStunComp` | un projectile ou un véhicule qui explose | `explosionStun.radius 8 30`, `.time 4`, `.trail 0.4`, `.blur 60`, `.sway 2`, `.sprint 0`, `.sound S_Nom`, `.muffle 80`, `.soundSpeed 55` |
| `DownStateComp` | un soldat | `downState.sound S_Nom` ou un fichier `Common/…/coeur.wav` (sans la ligne : le cœur du moteur ; `none` : rien), `.muffle 100` (aigus perdus), `.far 60` ou `.far 15 100` (faiblesse, au début et à la fin) : ce qu'il reste du combat tant qu'il est à terre |
| `HitReactionComp` | un soldat | `hitReaction.view 5`, `.weapon 11`, `.time 0.08 0.3`, `.fullDamage 30` |
| `ProjectileSuppressionComp` | un projectile | `suppression.nearMiss 2`, `.nearMissRadius 2`, `.impact 0`, `.explosion 0`, `.explosionHold 3`, `.maxLevel 60` |
| `SuppressionMeterComp` | un kit ou un soldat | `suppressionMeter.size 100`, `.lockTime 1`, `.reductionPerSecond 20`, `.sound S_Nom` |

- **Sonné**, un joueur voit flou, entend mal et ne peut pas courir ; un bot n'y voit plus rien et reste baissé. Un véhicule fermé protège, un mur enlève la moitié.
- **Votre propre son** : n'importe quel gabarit `Sound`. Une boucle (`loopCount 0`) suit l'état, `loopCount 1` est joué une fois. Jusqu'à trois lignes sonnent ensemble, `none` fait le silence, sans ligne c'est le son du moteur.
- **La suppression** se compte par balle : penser à une seconde de tir. 2 pour un fusil, 4 pour une mitrailleuse, 12 pour une 12,7 mm. `maxLevel` est le niveau que cette balle seule ne dépasse jamais. Les bots ont peur selon les mêmes nombres.
- **Pour essayer** sans personne : `openbf2.feel.tryStun 3` (mètres), `openbf2.feel.tryHit 50 0.8` (part de vie perdue, côté), `openbf2.feel.tryPressed 100`. L'atelier les a tous, une fois ressentis.
- **Sur un serveur**, `openbf2.feel.wholeBlur 1` empêche les joueurs de réduire le flou pour eux-mêmes.

Le détail : `docs/stun.md` et `docs/suppression.md` du dépôt.

### Tomber et mourir

`openbf2.feel.death 1`, puis `DeathCameraComp` sur les soldats, et sur les véhicules qui veulent leurs propres valeurs. Un soldat sans composant garde la caméra d'origine.

| `ObjectTemplate.deathCamera.…` | Valeur | Effet |
|---|---|---|
| `kick` | 12 | degrés dont le coup le plus fort pousse la tête |
| `fall`, `blast` | 0.8, 0.5 | part du mouvement de la tête suivie dans la chute ; pareil quand une explosion l'emporte |
| `look` | 80 | degrés de chaque côté où il peut regarder à terre |
| `fade` | 70 | % de lumière perdue quand on ne peut plus le relever |
| `head` | 0.4 | secondes de noir après une balle dans la tête |
| `revive` | 0.6 | secondes pour se relever |
| `rise` | 1.8 | secondes pour sortir du corps |
| `distance` | 7 | mètres au-dessus de lui à la fin ; sur un véhicule, en tailles du véhicule (2) |

Le détail : `docs/death-camera.md` du dépôt.

## La création de partie

Un réglage que le mod ne déclare pas est grisé, replié en bas de l'onglet, avec la ligne à écrire. Un réglage auquel le joueur ne touche pas garde la valeur du mod.

Le mod choisit les onglets, les lignes et les valeurs proposées, et peut ajouter les siennes :

```
pageBuilder.addToList match.rules night
pageBuilder.setList match.night.values 0 1 2
pageBuilder.setValue match.night.line "run scripts/night.con #"
pageBuilder.setText rule.night "Combat de nuit" french
```

La ligne est donnée à la console une fois la carte chargée ; `#` devient la valeur choisie.

## Quand quelque chose ne marche pas

- **Ouvrez `OpenBF2.log`**, à côté de `BF2.exe` (dans `Documents\Battlefield 2` si ce dossier est protégé ; `OpenBF2_server.log` pour un serveur dédié). Il dit ce que le mod déclare, ce qu'il ne déclare pas et, après un `!`, ce qui est mal écrit, avec le fichier, la ligne et ce qui était sans doute voulu : `Scripts: openbf2.con(12): openbf2.combat.damageNumber: there is no such line; did you mean openbf2.combat.damageNumbers?` Il est refait à chaque lancement. Rien ne s'arrête pour une faute de frappe.
- Dans la console : `openbf2.functions` liste ce qui est en place et qui l'a dit, `openbf2.command.assets` les moyens du commandant.
- Les accessoires d'armes (`Menu\Accessories`), les kits à composer (`Menu\KitBuilder`) et les musiques (`Menu\Music.con`) n'ont pas besoin de ligne : leur fichier suffit.
