# Couches visuelles du soldat

[CHOSEN, not recovered] [Locomotion](https://github.com/Ryan1490/OpenBF2/issues/11) et [actions](https://github.com/Ryan1490/OpenBF2/issues/17). Essai optionnel par-dessus [les transitions](animation-visual-transitions.md).

## Activer ou retirer une couche

Les options sont absentes par défaut. Pour l'essai complet, compiler le client et le module de rendu avec les options du graphe 3P et les définitions ci-dessous valant 1. Garder la même révision pour les deux modules. Le serveur dédié ne consomme aucune couche.

| Lot | Définition | Portée |
|---|---|---|
| 4.4 | `BF2_ANIM_FOOT_SYNC` | Phase de la foulée visuelle, en complément de `BF2_ANIM_STRIDE`. |
| 4.5 | `BF2_ANIM_RISE` | Raccord initial du couché vers debout ou accroupi, pendant 155 ms. |
| 5.1 | `BF2_ANIM_LAYERS` | Masques, rotations locales et canal de poses. Requis par 5.2 à 5.5. |
| 5.2 | `BF2_ANIM_ADDITIVE` | Nuque et tête 3P. Respiration, début du tir et réaction à un impact. |
| 5.3 | `BF2_ANIM_CATALOG` | Sélection de variantes de mouvements existants. Requis par 5.4 et 5.5. |
| 5.4 | `BF2_ANIM_EQUIPMENT` | Observation d'un état d'équipement explicitement déclaré. |
| 5.5 | `BF2_ANIM_GESTURES` | Gestes compatibles reçus par [la radio](radio-emotes.md). Retirer cette option pour reprendre le chemin historique. |

La simulation conserve les événements, les délais de tir, la visée, les collisions et les messages réseau. La copie de rendu n'est jamais réutilisée comme pose de simulation. Une requête de geste admise emprunte uniquement le chemin visuel. Le gestionnaire radio décide toujours de l'envoi et du son. La vue 1P reste celle du mod.

## Marqueurs de foulée

Fichier facultatif `AnimationFootsteps.txt` à la racine du mod actif. Une ligne par groupe d'animations et direction, avec deux instants en millièmes du cycle du clip. Le premier repère est l'appui gauche et le second l'appui droit. Les valeurs illustrent la syntaxe et doivent être relevées sur les animations du mod.

```text
# groupe direction gauche droite
stand_walk 0 850 420
stand_walk 1 400 920
```

Directions 0 avant, 1 arrière, 2 et 3 latérales dans l'ordre des pistes BF2. La distance circulaire doit être comprise entre 250 et 750. Un repère explicite remplace le décalage arrière pour sa direction. Une direction absente conserve son décalage BF2. Maximum de 96 lignes de données et 128 associations chargées. Aucun son de pas n'est généré.

## Catalogue et équipement

Fichier facultatif `AnimationActions.txt` à la racine du mod actif. Les noms désignent des groupes d'animations déjà chargés par le même modèle. L'action est identifiée par le nom du groupe natif actif. Une nouvelle ligne n'invente aucune commande de jeu. Exemple fictif pour un mod qui déclare déjà ces groupes.

```text
# source posture allure vue visee appui etat cible masque
salute 0 0 1 0 0 0 salute_idle support
salute 1 * 1 0 0 0 salute_crouch head
@equipment bipod_open 1 0
@equipment bipod_ready 2 1
@equipment bipod_close 3 0
@equipment bipod_stowed 0 0
```

- Posture 0 debout, 1 accroupi, 2 couché. Allure 0 arrêt, 1 marche, 2 course, 3 sprint.
- Vue 0 première personne, 1 troisième personne, 2 siège. Seule la vue 1 du soldat à pied est raccordée ici. Le catalogue peut décrire un siège ou une mort sans prendre la main sur le véhicule ou le corps inerte.
- Visée et appui valent 0 ou 1. Les états d'équipement 0 à 3 suivent l'ordre rangé, déploiement, déployé, rangement. La directive `@equipment groupe état appui` lit le temps de l'animation d'équipement déjà lancée. Seule une déclaration du mod fait foi. Les règles de hauteur, d'angle, de vitesse et de permission du contrôleur sont testables indépendamment, sans donner de nouvelle capacité à une arme.
- `*` autorise explicitement une substitution sur cet axe. La variante ayant le plus de critères précis gagne. Deux variantes de même précision susceptibles de se recouvrir invalident le fichier. Les masques disponibles sont `head`, `support` et `gesture` (les deux).
- Maximum de 128 variantes, 48 signaux et 1 024 associations. Noms ASCII de 63 caractères au plus. Les deux fichiers acceptent 512 lignes au plus, des commentaires sur ligne commençant par `#` et des lignes de moins de 191 octets. Un fichier invalide est ignoré en entier. Relancer le client après modification.

Les deux groupes doivent contenir chacun un seul clip commençant à zéro, de durée compatible et avec le même mode de boucle. Les groupes de locomotion et de post-animation, les pistes manquantes et les animations incompatibles conservent leur chemin d'origine. Le catalogue choisit un seul remplacement par pose, avec priorité à l'objet tenu.

## Pose et geste radio

Le bit 30 du graphe indique que les 80 relations de parenté ont été vérifiées. Sur une autre hiérarchie, les nouvelles couches corporelles s'effacent. La foulée conserve ses vérifications indépendantes. Les corrections s'appliquent aux rotations locales. Le parent corrigé porte ses descendants, même s'ils n'ont pas de piste propre. Les offsets articulaires sont ceux du squelette courant.

La sortie du couché reprend le problème documenté par BF2CE dans `313fc36dd` et `9d9cc63f6`. Le rendu conserve les 14 repères du bas du corps et du thorax puis transporte le haut du corps courant. La simulation ne modifie aucun poids de lecteur. Une discontinuité de visibilité ou de temps annule le raccord.

Le chemin radio reconnaît les déclencheurs communs `affirmative`, `negative`, `thanks`, `sorry`, `pointy_finger`, `point`, `comms`, `wave` et `headshake`. Il choisit une variante une fois et échantillonne le clip avec un cache privé. Le fondu d'entrée conserve la plus longue durée entre le déclencheur parent et le groupe, avec un minimum de 60 ms. Les groupes porteurs d'événements et les arbres inconnus gardent le comportement radio précédent. Le bras de tir, l'arme et les jambes restent sous le contrôle natif. La main libre rejoint la prise courante par fondu. Un changement d'objet invalide le geste.

Le suivi des effets et la publication des poses utilisent chacun 256 groupes de quatre entrées. Quand les quatre sont occupées, la plus ancienne mise à jour est remplacée. Une lecture vérifie l'identité, le numéro du graphe et la stabilité de la copie. Si elle échoue, l'affichage reprend la pose native pour cette couche. Une lecture seule ne remplace jamais une entrée.

## Contrôles

Compiler les scénarios C++14 avec assertions actives dans `Code/Tests` pour x86 et x64. Exécuter `animation_sync`, `animation_prone`, `animation_layers`, `animation_additive`, `animation_catalog`, `animation_equipment`, `animation_gestures` et `animation_combined`. Contrôler aussi les essais existants de foulée, appuis, caméra et transitions.

En jeu, comparer la même carte et le même mod. Vérifier les quatre directions avec et sans marqueurs, les interruptions de recharge en se relevant, la prise près du visage, les gestes pendant le tir et le retour à l'arrêt. Contrôler séparément le joueur, le bot et un observateur distant. Une mesure isolée du calcul de pose ne donne pas le coût total du client.
