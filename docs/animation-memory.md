# Mémoire des animations

[CHOSEN, not recovered] [Discussion du lot 0.2](https://github.com/Ryan1490/OpenBF2/issues/6).

Compiler le client avec `BF2_ANIM_MEMORY=1`. Sous MSVC, ajouter `/DBF2_ANIM_MEMORY=1` à `_CL_` et recompiler les unités concernées. Par défaut et sur serveur dédié, le préprocesseur écarte les sondes. Définir `BF2_ANIM_MEMORY_OUT` avant le lancement avec un préfixe de fichier neuf dans un dossier existant. Sans préfixe, aucun relevé. À la fermeture normale, lire `<préfixe>.memory.csv`. Un fichier existant est préservé.

Chaque fil réserve une ligne de compteurs en mémoire à sa première opération. Rejeter le relevé si `overflow` est non nul (plus de 128 fils). Additionner les appels, allocations, libérations et octets de chaque site sur tous les fils avant division. Pour `peak_capacity`, prendre le maximum en éléments. Une ligne absente vaut zéro dans un relevé valide. Une division par zéro est indéfinie.

| Site | Périmètre |
|---|---|
| `load` | Deux tableaux du squelette avec leurs préfixes et matrices après lecture de l'en-tête SKE. |
| `create` | Tableaux d'os et de matrices lors de l'affectation d'une instance. |
| `release` | Libérations de ces tableaux, y compris lors de la réaffectation. |
| `queue` | Changements de capacité aux insertions simples ou mélangées et au vidage. Libération résiduelle à la destruction. |
| `pose` | Appels à `executeAnimations`, même à file vide. |
| `used_bones` | Réservation initiale et libération finale du vecteur local du soldat 3P. Capacité observée aux deux bornes. Les croissances intermédiaires dans la géométrie et les ajouts d'arme échappent au décompte. |
| `play_request` | Appels à `playBundle`, réutilisations comprises. |
| `pose_transition` | Changements effectifs de posture dans `setTriggerPose` et opérations synchrones sur les lecteurs pendant cet appel. |
| `player` | Créations et destructions de lecteurs hors de cet appel, y compris effets différés. |

Par pose, diviser les allocations et les octets de `queue` par les appels de `pose`. Pour la liste d'os, diviser par ses propres appels. Par changement de posture, diviser les octets et les allocations de `pose_transition` par ses appels. Pour isoler le régime stable, sélectionner une séquence à charge constante sans création ni changement de posture. Le relevé agrège tout le processus. Un parcours mixte ne permet pas de soustraire a posteriori les premières poses.

Les octets représentent le stockage demandé aux sites observés, hors métadonnées du tas, allocations internes des lecteurs et nœuds de liste. Les compteurs de file déduisent un remplacement du stockage d'une seule opération sur le vecteur. Ils ne mesurent pas la mémoire résidente. Les opérations différées d'autres branches doivent être examinées lors de l'intégration.

## Contrôle

Compiler `Code\Tests\animation_memory.cpp` en C++14 sans `NDEBUG`, avec le réglage à 0 puis 1. Exécuter avec et sans préfixe. L'ajout de `BF2_MEMORY_TEST_SKELETON` nécessite de lier les objets du client avec les mêmes réglages et une entrée console. Le test exerce l'affectation, le rejet d'un poids nul, les deux insertions, le vidage et la destruction sur un squelette synthétique sans os.
