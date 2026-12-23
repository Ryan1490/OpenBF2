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
