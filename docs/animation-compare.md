# Comparaison des animations

[CHOSEN, not recovered] [Discussion du lot 0.3](https://github.com/Ryan1490/OpenBF2/issues/7).

## Messages de BundlePlayer

Compiler le client avec `BF2_ANIM_COMPARE=1`. La compilation par défaut et le serveur dédié n'incluent ni tampon témoin ni seconde lecture. Recompiler `BundlePlayer.cpp` après un changement de définition.

Au début de chaque mise à jour, le témoin copie le curseur et lit les entrées déjà dues à cet instant. Il conserve au plus 64 intentions de son ou d'effet sur la pile. L'envoi effectif est le seul à avancer le curseur du lecteur et à appeler l'objet. La comparaison porte sur la date du marqueur au bit près, le type, l'identifiant et le numéro du message, dans l'ordre de la liste. Une entrée sans destinataire avance comme d'habitude. Une modification de la liste ou de l'heure depuis un rappel peut invalider la prévision initiale et doit être examinée.

À la sortie de chaque fil participant, lire `BF2_ANIM_COMPARE` sur la sortie d'erreur. Additionner `updates`, `messages`, `different` et `overflow`. Un contrôle exige des messages observés, zéro mise à jour différente et aucun dépassement. Un arrêt brutal ou l'absence de ligne ne prouve rien. `first` donne le premier écart du fil, `index` son rang à partir de zéro. Les codes 8 à 11 indiquent respectivement une fin prématurée, un envoi excédentaire, une divergence de contenu ou d'ordre, et une capacité dépassée. Même en cas de dépassement, tous les messages sont envoyés.

Le périmètre se limite aux intentions à la frontière de `handleMessage`. Il ne couvre ni le traitement ultérieur du message, ni les paquets réseau, ni les marqueurs jamais atteints à cause d'une erreur antérieure du curseur.

## Poses terminées

`compare::pose` lit les instantanés du contrôle de `feat/jobs` sans les recopier. La branche autonome fournit le comparateur. Son appel dans `SoldierPoseBatch` relève de l'intégration avec cette branche. Seules les poses déjà admises par le contrôle parallèle sont rejouées. Les contrôleurs et les envois de messages restent en dehors de la seconde évaluation.

`field` vaut 0 pour l'égalité, 1 pour des dimensions incohérentes ou une file non consommée, 2 et 3 pour les matrices locales et finales, 4 pour l'état d'un os, 5 à 7 pour la cible, les indices et la matrice IK. `index` identifie l'os ou la contrainte et `component` le coefficient. Les octets de remplissage ne participent pas au contrôle.

## Essais

Compiler `Code\Tests\animation_compare.cpp` en C++14 sans `NDEBUG`. Pour exercer le lecteur, ajouter `BF2_COMPARE_TEST_PLAYER` et lier les objets du client avec une entrée console. Tester `BF2_ANIM_COMPARE` à 0 puis à 1. Le récepteur de test vérifie les messages publiés, leur nombre, les instants égaux, l'absence de destinataire, le dépassement et la conservation du prochain tirage aléatoire.

Le test appelle directement `BundlePlayer::update` avec un objet synthétique conservé jusqu'à la fin du processus, sans gestionnaire de scène. Il franchit une fin de boucle et répète deux mises à jour de durée nulle. Avec les sondes, les deux scénarios cumulés doivent donner `updates=15 messages=72 different=0 overflow=1 first=11 index=64`. Ce dépassement unique est injecté par le test. Un dépassement en partie invalide toujours le relevé.
