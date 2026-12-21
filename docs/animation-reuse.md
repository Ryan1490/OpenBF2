# Réutilisation des allocations d'animation

[CHOSEN, not recovered] [Discussion de la phase 1](https://github.com/Ryan1490/OpenBF2/issues/8).

## File des contributions

Sur le client Windows, compiler `Skeleton.cpp` avec `BF2_ANIM_REUSE_STAGES=1` pour vider la file après répartition en gardant sa capacité. Le serveur dédié conserve le comportement de sa plateforme. La valeur par défaut est inactive. Recompiler sans la définition pour rétablir le comportement historique.

Chaque squelette conserve son propre vecteur. Aucune réservation globale, aucune limite arbitraire. Le stockage peut croître pour une pose plus chargée. La capacité maximale atteinte reste affectée au squelette jusqu'à sa destruction. Les contributions ont déjà été copiées dans la table de mélange lors du vidage. Un appel de préparation sans vidage garde son contenu intact.

Lier `Code\Tests\animation_stages.cpp` aux objets du client avec la même définition pour le test et `Skeleton.cpp`. Le scénario alterne files de 2, 32 et 0 contributions. Il contrôle l'ordre, les préparations sans vidage et la capacité sur 64 cycles après amorçage. Les essais sur démos doivent aussi vérifier les poses et les messages, puis mesurer le temps sans sondes.
