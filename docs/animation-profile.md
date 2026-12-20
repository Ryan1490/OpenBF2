# Mesures des animations du client

[CHOSEN, not recovered] [Discussion du lot 0.1](https://github.com/Ryan1490/OpenBF2/issues/5).

Compiler le client et RendDX9 avec `BF2_ANIM_PROFILE=1`. Sous MSVC, ajouter `/DBF2_ANIM_PROFILE=1` à `_CL_` pour une compilation propre de toutes les unités concernées. Changer cette variable seule ne force pas Ninja à recompiler. Sans définition, ou sur le dédié, les appels de mesure disparaissent.

Avant le lancement, donner à `BF2_ANIM_PROFILE_OUT` un préfixe de fichier inédit dans un dossier existant. L'absence de préfixe coupe les chronomètres. La fermeture normale écrit `.client.csv` et `.renderer.csv` séparément, sans remplacer un fichier existant. Utiliser un préfixe par processus. Une sortie forcée peut ne laisser aucun relevé.

Le niveau normal englobe la lecture des pistes dans le mélange. `BF2_ANIM_PROFILE_FINE=1` chronomètre chaque demande de piste et la soustrait au mélange. Mesurer la surcharge de ce mode séparément. La durée inclut les interruptions du fil. Ce sont des durées écoulées, pas des cycles processeur.

| Étape | Unités cumulées |
|---|---|
| `controller` | Appels de mise à jour des systèmes, y compris armes et véhicules |
| `triggers` | Passages dans la section des déclencheurs non verrouillés |
| `sample` | Appels à `getValue` ou `getBonePose`, même si la piste est absente |
| `blend` | Contributions en file avant répartition par os |
| `hierarchy` | Os du squelette parcouru, y compris ceux désactivés |
| `ik` | Appels du solveur |
| `palette` | Matériaux lors des reconstructions hors cache |
| `batch_wall` et `job_wait` | Réservés à l'intégration de `feat/jobs`, respectivement poses soumises et fins de lots partagés |

Une ligne par étape utilisée et par fil dans chaque module. `calls` compte les passages, `inclusive_ns` leur durée totale et `exclusive_ns` exclut les sous-appels instrumentés du même fil. Ne jamais additionner le temps de tous les fils pour estimer la durée d'une image. `overflow` non nul invalide le relevé (plus de 128 fils distincts depuis le démarrage du module). Les indices des fils sont locaux au module.

Le contrôle `Code\Tests\animation_profile.cpp` se compile en C++14 avec les mêmes définitions que le client instrumenté. L'exécuter sans préfixe puis avec deux préfixes neufs, une fois par niveau. Il vérifie la séparation des fils, les appels et la soustraction des temps imbriqués.
