# Corps à la première personne

[CHOSEN, not recovered] [Ryan1490/OpenBF2#19](https://github.com/Ryan1490/OpenBF2/issues/19).

## Activer l’essai

Définir `BF2_ANIM_BODY1P=1` à la compilation du client Windows et de RendDX9.
Lancer ensuite le processus avec la variable d’environnement homonyme à `1`.
Sans cette variable, la vue d’origine reste active. Aucun fichier de mod à modifier.
Le rendu ignore la vue hybride si le client n’exporte pas `BF2_LocalBodyV1`.

## Pose du soldat local

Le client conserve le solveur des mains, les attaches de l’arme, la caméra et les
événements du mod. Seul le soldat humain local à pied peut fournir une seconde
pose à la vue 1P. Elle utilise les données du mouvement avant le traitement de
l’arme. Les seuils de démarrage et d’arrêt, l’allure, les retournements et les
durées de transition viennent de `LocomotionGraph.h`. Le modèle 3P utilise
sa propre horloge visuelle. Les diagonales combinent les clips longitudinaux et
latéraux du mod. Les rotations locales sont mélangées avant la résolution des
parents. Le torse hérite du bassin et conserve les transformations locales du
squelette de référence.

L’adaptateur lit onze pistes sans avancer les événements ni le générateur
aléatoire. Le décodeur utilise un cache privé sur la branche de calcul parallèle.
Sur la branche série, il restaure les octets du cache partagé. Le système de
collision et les données réseau restent indépendants. Une hiérarchie différente
des 80 os attendus, une posture inconnue ou un clip principal inexploitable
invalident la vue hybride. Les véhicules, échelles et soldats à terre blessés
conservent la vue habituelle.

## Foulée du corps local

Avec le registre des fonctions, ajouter `BF2_ANIM_BODY_STRIDE=1` au client et
le dossier `Code/BF2` aux inclusions. Le mod déclare
`openbf2.animation.bodyStride 1` dans `openbf2.con`. Ligne absente ou à zéro,
le prototype du corps garde sa sélection précédente. La ligne seule ne
déclenche ni la vue expérimentale ni les gestes.

La vue suit les enfants directs du sélecteur de posture de `root` et leurs
vitesses nominales. Le nom des groupes, des pistes et des valeurs est libre.
Debout, deux groupes à quatre axes et un sprint avant facultatif partagent
un cycle. Accroupi ou couché, un groupe à quatre axes suffit. Les diagonales
gardent la composante de course pendant un sprint. Le recul utilise le
décalage temporel de la piste latérale et les marqueurs d’appui disponibles.
La vue ne fait pas jouer le système 3P. Les clips, leurs événements et les
valeurs de simulation restent intacts.

Un groupe ambigu, une piste manquante ou un rythme aberrant ramène au
choix précédent par fondu. Si ce choix échoue aussi, seuls les bras natifs
restent visibles. Les contraintes de hiérarchie et de géométrie restent
celles de la vue hybride. Vérifier `Code/Tests/animation_body.cpp` avec
les assertions actives. Les parcours pilotés par `BF2_INPUT_SCRIPT`
produisent une trace bornée `BF2_BODY_STRIDE`. Zéro piste indique le repli.

## Géométrie

La durée de vie des instances s’inspire du travail d’OpenBF2CE `e6e148403`.
Le client les libère avec le soldat. La vue vérifie la géométrie des bras et
l’adresse de leur palette avant de dessiner le corps, puis le kit si disponible.
Les matrices restent valides jusqu’au traitement de la file de rendu.

Au chargement, le moteur vérifie la déclaration des sommets et les plages
d’indices. Il sélectionne les triangles du bassin, des jambes et de la colonne
et ajoute leurs indices après ceux d’origine. La ligne de matériaux privée reste
hors des niveaux de détail déclarés. Sa liste de textures emprunte les références
de la ligne d’origine. Son bloc de paramètres est initialisé et détruit avec les
autres matériaux. Aucun maillage du jeu n’est réécrit.

## Contrôles

Exécuter `Code/Tests/animation_body.cpp` avec assertions sur x86 et x64. En partie
automatisée, `BF2_HYBRID` indique la résolution des poses et `BF2_HYBRID_DRAW`
les triangles soumis. Vérifier aussi les images en regardant vers les pieds, au
repos, en mouvement, accroupi et couché. Comparer les passages en véhicule,
les changements de kit, le tir, la recharge et la réapparition avec l’option coupée.

Ce lot est hybride. L’ombre complète du joueur, les gestes synchronisés entre
vues et le remplacement des bras par un squelette unifié restent à qualifier.

## Raccord du torse aux bras en vue hybride

[CHOSEN, not recovered] [Ryan1490/OpenBF2#19](https://github.com/Ryan1490/OpenBF2/issues/19).
Ajouter `BF2_ANIM_SHOULDERS=1` à la compilation de la vue hybride du client
et lancer avec les variables `BF2_ANIM_BODY1P=1` et `BF2_ANIM_SHOULDERS=1`.
Sans les deux, le raccord reste coupé. Aucun changement de DLL graphique.

Un mod peut écrire `ObjectTemplate.firstPersonShoulderFollow 35` sur son
modèle de soldat actif. L’entier remplace le poids de suivi en pour cent.
La valeur 0 le coupe et −1 rétablit le réglage automatique (50 %). Une
valeur numérique hors intervalle coupe le suivi. Aucune commande requise.
Limiter cette commande aux versions qui la déclarent.

Le joueur local doit héberger la partie. Un serveur distant, même OpenBF2,
ne bénéficie pas du raccord tant que sa prise en charge n’est pas négociée.
La première version reconnaît les chaînes BF2 à 70 et 80 os en vérifiant les
parents et les identifiants des poignets. Elle lit la direction entre les
épaules au repos puis après les contraintes de l’arme. Leur écart pilote le
haut de la copie 3P autour de la colonne, limité à 12° au poids maximal.
La vue, les mains, les appuis et les attaches natives ne sont pas modifiés.
Une rupture de vue, une durée d’image au-delà de 125 ms ou une ressource
incompatible annule le suivi. Le corps reste hybride.

Le contrôle `Code/Tests/animation_shoulders.cpp` couvre les quatre cadences,
les profils indépendants, les replis et la conservation des longueurs.
`BF2_SHOULDERS` est réservé aux essais avec `BF2_INPUT_SCRIPT`.

## Caméra et inertie à la première personne

Compiler séparément l’option `BF2_ANIM_VIEW=1` dans le client Windows et
RendDX9. Activer la variable de même nom à `1` pour ce processus uniquement.
L’option fonctionne avec ou sans le corps hybride. Sans DLL compatible, la
seconde vue conserve la transformation native. Sans option, aucun traitement
supplémentaire de la vue. Aucun paramètre obligatoire dans les mods.

Les trois réglages facultatifs sont des pourcentages entiers de 0 à 100.
Une valeur absente ou invalide vaut 100. Zéro conserve le comportement natif
du canal concerné.

| Variable | Effet visuel |
| --- | --- |
| `BF2_HEAD_MOTION` | Roulis de respiration, foulée, pas latéral et rotation |
| `BF2_VIEW_SHAKE` | Amortissement des secousses d’origine et réponse aux dégâts et aux réceptions de saut |
| `BF2_WEAPON_INERTIA` | Déplacement relatif des mains et de l’arme, réduit pendant la recharge |

Le soldat publie son mouvement dans `handleFrameUpdate`, juste après
`updateAnimationSystems`. La caméra le consomme une seule fois avant le
réglage des deux vues. Le dessin du corps arrive ensuite et prépare la phase
suivante. Une vue absente ou incompatible invalide les données de l’image.

Le client lit la vitesse avant la sélection des clips d’arme. Il suit la phase
des jambes quand elle est disponible. Un squelette personnalisé sans cette
phase utilise une cadence calculée d’après la vitesse. Les ressorts amortis
utilisent la durée de l’image et le déplacement angulaire entre deux vues.
Les variations de santé utilisent la fraction de points de vie du mod.

Le roulis est appliqué sur une copie de la vue au rendu de la scène. L’œil,
la direction de visée et le recul natif sont conservés. Une lecture limitée
à cette image isole les composantes explosion, véhicule et vitesse pour
éviter de les ajouter deux fois. Le rendu interroge `BF2_WeaponViewV1`
pour la vue secondaire partagée par les bras et l’objet tenu. Sa translation
est limitée à 10 mm par axe transversal et 8 mm en profondeur. Le corps
reste dans la vue principale. Les os, les projectiles, le réseau et les
entrées souris ne reçoivent aucun de ces décalages.

Le zoom, une caméra incompatible, une image sans soldat local éligible ou
une interruption de plus de 100 ms coupent les effets. Le changement de
soldat, d’arme, de caméra ou une téléportation réinitialisent les ressorts.
Les démos en lecture, les véhicules, la nage, les échelles et la chute libre
conservent le rendu habituel.

Exécuter `Code/Tests/animation_view.cpp` avec assertions x86 et x64.
Pendant les parcours automatisés, `BF2_VIEW` publie des échantillons de la
correction de roulis en degrés et des trois décalages en millimètres.
`BF2_VIEW_DRAW` contrôle la matrice relue dans la vue d’arme. Vérifier la
visée, les changements d’arme et le retour à l’arrêt avec un parcours témoin
sans l’option. Ces journaux sont réservés aux essais avec `BF2_INPUT_SCRIPT`.

## Bras et gestes du menu radio

[CHOSEN, not recovered] Ryan1490/OpenBF2#19. Compiler le client et
RendDX9 avec `BF2_ANIM_UNIFIED=1` en plus des options du corps, des
épaules, du graphe, des couches, du catalogue et des gestes. Activation
locale par `BF2_ANIM_BODY1P=1` et `BF2_ANIM_UNIFIED=1`, sur le joueur
à pied qui héberge. La valeur 0 de `ObjectTemplate.firstPersonShoulderFollow`
désactive aussi le raccord. Les fichiers du mod restent facultatifs.

Le corps de présentation reprend les deux prises après résolution des
bras natifs. Seul le bras d’appui 1P peut emprunter les rotations du
geste 3P. Les deux chaînes restent distinctes pour le dessin. La chaîne
de tir, la caméra, l’arme et le squelette de collision restent natifs.
La couche radio garde son horloge en changeant de vue. Aucun second
message, son, événement ou lecteur de clip n’est créé.
La position du poignet d’appui est ramenée progressivement dans le bas
gauche du repère de la caméra en fonction du poids du geste. L’épaule
reste fixe. La flexion du coude suit les longueurs des segments et le
côté de flexion animé. La paume garde son orientation et les doigts
leur pose. Les chaînes dégénérées conservent le mouvement sans recadrage.
La profondeur visée dépend de la longueur du bras. La base et le bout
de l’index bornent le déplacement latéral pour dégager la ligne de visée
dans la limite de la portée de l’épaule et du cadrage du poignet.
Ce cadrage est indépendant du nom de l’arme et du message. Il ne garantit
pas que tous les doigts soient visibles avec toutes les projections.

Il faut une association existante du mod, un geste simple sans événement
et une arme à feu qui autorise les gestes. Le tir, le zoom et la recharge
rendent la main à sa prise courante. Une autre arme, un squelette inconnu,
un geste de tête seul ou une piste de bras incomplète gardent les mains
natives. Voir [gestes radio](radio-emotes.md). Tester les deux architectures
avec `Code/Tests/animation_unified.cpp` et les assertions actives.
