# Décors — générateur (P8.A1, P8.B2)

## Sapin de Noël lumineux

| Ressource | Valeur |
|---|---|
| Identifiant | `decor.xmas_tree` (famille `decor` du catalogue `assets/rail_catalog.json`) |
| Fichier | `assets/models/decor_xmas_tree.glb` (1 912 triangles ; matières `pot`, `gold`, `trunk`, `leaf`, `leaf_dark`, `star` émissive, `wire`, `switch`, `button`) |
| Origine | modèle original TinyTracks produit par `generate.py` (trimesh, numpy, versions épinglées de `tools/requirements-linux-assets.txt`) ; aucune géométrie externe |
| Paramètres | constantes en tête de `generate.py` : pot de 0,36 de haut, quatre étages de feuillage (`TIERS`), étoile à 2,48, spirale de guirlande de 0,62 à 2,18 sur 3,25 tours, 40 ampoules, boîtier en (1,2 ; 0) |
| Licence | modèle 3D original : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; le script générateur relève de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Repère** : 1 unité = 64 mm, Y vers le haut, sol à Y = 0, origine au centre du pot. Hauteur hors tout 2,7 unités (environ 17 cm), portée 1,30 depuis l'axe (boîtier compris).
- **Ampoules** : elles ne sont pas dans le GLB. `generate.py --catalog assets/rail_catalog.json` écrit dans le catalogue leurs 40 positions (`lights.bulbs`, régulières sur la spirale qui porte le fil), le centre du boîtier (`lights.switch`), l'empreinte au sol (octogone de rayon 1,45) et la hauteur. Le jeu lit ces données, place les ampoules selon la pose du sapin et les colore à chaque image (`world/garland` : automatique, arc-en-ciel, chenillard, scintillement, respiration, alternance).
- **Boîtier** : posé au sol hors du feuillage, du côté +X, relié au pot par le câble ; un clic dessus change l'effet de la guirlande (`railway/decor`, zone de clic de 0,3 unité).
- **Contrôles du générateur** : pose au sol, budget de 3 000 triangles, modèle contenu dans son empreinte, ampoules sous l'étoile et dans la portée du feuillage.

Reproduction, depuis la racine du dépôt :

```sh
python art/prototypes/decor/generate.py assets/models --catalog assets/rail_catalog.json
```

## Lampadaire (P8.B2)

| Ressource | Valeur |
|---|---|
| Identifiant | `decor.street_lamp` (famille `decor` du catalogue `assets/rail_catalog.json`) |
| Fichier | `assets/models/decor_street_lamp.glb` (330 triangles ; matières `iron` vert sapin, `brass`, `glass` émissive) |
| Origine | modèle original TinyTracks produit par `generate.py` (même script que le sapin) ; aucune géométrie externe |
| Paramètres | constantes `LAMP_*` de `generate.py` : pied octogonal, mât jusqu'à 2,4, trois bagues dorées, lanterne vitrée de 2,44 à 2,78, toit pyramidal et fleuron ; hauteur hors tout 3,05 ; empreinte octogonale de rayon 0,5 |
| Licence | comme le sapin : modèle 3D original hors de la concession PolyForm Noncommercial ; script sous PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Lumière** : elle n'est pas dans le GLB. `generate.py --catalog` écrit le centre de la lanterne (`night_lights`) ; la nuit, le jeu l'allume (lumière orangée et halo) et pose une flaque de lumière ronde au sol (`rendering/vehicle_lights`).
- Le décor n'a pas de guirlande : `lights` est facultatif depuis P8.B2.

## Arbres et buisson (N4.1)

Six essences et un buisson, originaux, au style jouet : chêne rond, bouleau élancé au tronc blanc marqué de noir, peuplier en fuseau, arbre fruitier, sapin à étages coniques, pin parasol au fût roux et au houppier plat, buisson bas. Aucune géométrie externe ni modèle d'arbre existant repris.

| Ressource | Valeur |
|---|---|
| Identifiants des modèles | `tree_<essence>_<variante>_<partie>` (essences `oak`, `birch`, `poplar`, `fruit`, `fir`, `umbrella_pine`, `bush` ; variantes `a`, `b`, `c` ; parties `wood`, `leaves`, `blossom`, `fruit`, `snow`), `tree_leaf_carpet`, aperçus `decor_tree_<essence>` et `decor_tree_random` |
| Fichiers | `assets/models/*.glb` : 75 parties (fleurs et fruits pour le fruitier et le buisson seulement), 7 aperçus, le bosquet de la tuile « au hasard », le tapis de feuilles |
| Origine | modèles originaux TinyTracks produits par `trees.py` (trimesh, numpy, versions épinglées de `tools/requirements-linux-assets.txt`) ; il réutilise `frustum` de `generate.py` |
| Paramètres | constantes en tête de `trees.py` (`SHAPE_SEED` = 20261204, essences, variantes, parties, budget, hauteur maximale) et cotes de chaque fonction d'essence ; les tirages de forme (déformation des boules, angles, positions des fleurs et des fruits) viennent de `numpy.random.default_rng` initialisé par `SHAPE_SEED + 101 × essence + variante` : deux exécutions écrivent des fichiers identiques octet pour octet |
| Licence | modèles 3D originaux hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; le script relève de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Repère** : 1 unité = 64 mm, Y vers le haut, sol à Y = 0, origine au pied du tronc (le premier anneau du tronc est horizontal et pose au sol).
- **Parties** : `wood` (tronc, branches et rameaux, visibles l'hiver), `leaves` (feuillage aux matières claires `leaf` `#f0f0ec` et `leaf_shade` `#d2d6cf`, que le jeu teinte par instance selon la saison et la graine), `blossom` (fleurs blanches `#fff7f2` ou roses `#f4a9c0`), `fruit` (pommes rouges `#cf2f2a` ou dorées `#e9b234`, baies `#a3203c`), `snow` (neige `#f5f8fc` posée sur le dessus des branches, au creux de la fourche, en calottes sur les étages du sapin ou en plaques sur le pin parasol). Le jeu change l'aspect avec la saison sans nouveau modèle.
- **Variantes** : trois formes par essence (houppier rond, large et aplati ou haut ; nombre de boules et de branches ; nombre d'étages du sapin ; hauteur et finesse du peuplier ; nombre de bras du pin parasol ; fleurs blanches, roses ou mêlées et pommes rouges ou dorées du fruitier).
- **Écorces** : chêne `#7a5234`, bouleau `#eee8dc` et marques `#3b3633`, peuplier `#8b7356`, fruitier `#6f4b33`, sapin `#5c3b26`, pin `#a0603c`, buisson `#6a4a30` ; aucune matière métallique.
- **Tapis de feuilles** (`tree_leaf_carpet`) : disque irrégulier de rayon 1 et 0,022 de haut, feuilles éparses jusqu'à 1,25 ; clair, teinté et mis à l'échelle par le jeu au pied des feuillus en automne.
- **Aperçus** : `decor_tree_<essence>` reprend la variante `a` (bois, feuillage aux verts d'été `#4f9a45` et `#3c7e39`, fruits du fruitier) pour la vignette et le fantôme de pose ; `decor_tree_random` réunit un chêne, un sapin et un bouleau réduits.
- **Contrôles du générateur** : pose au sol, hauteur sous 6 unités, budget de 2 000 triangles par variante toutes parties comprises (fleurs et fruits ne sont jamais dessinés ensemble), parties bois, feuillage et neige présentes.

| Variante | Triangles | Hauteur | Portée |
|---|---|---|---|
| `oak_a` | 996 | 3,579 | 1,481 |
| `oak_b` | 1148 | 3,058 | 1,49 |
| `oak_c` | 1108 | 3,788 | 1,295 |
| `birch_a` | 1004 | 4,132 | 0,769 |
| `birch_b` | 872 | 3,808 | 0,76 |
| `birch_c` | 1136 | 4,402 | 0,704 |
| `poplar_a` | 672 | 4,298 | 0,629 |
| `poplar_b` | 672 | 3,79 | 0,733 |
| `poplar_c` | 672 | 4,573 | 0,567 |
| `fruit_a` | 1764 | 2,383 | 1,135 |
| `fruit_b` | 1916 | 2,414 | 1,145 |
| `fruit_c` | 1764 | 2,268 | 1,106 |
| `fir_a` | 152 | 3,2 | 1,0 |
| `fir_b` | 120 | 2,65 | 1,08 |
| `fir_c` | 184 | 3,36 | 0,9 |
| `umbrella_pine_a` | 928 | 3,454 | 1,755 |
| `umbrella_pine_b` | 1108 | 3,166 | 1,857 |
| `umbrella_pine_c` | 928 | 3,766 | 1,689 |
| `bush_a` | 1196 | 0,84 | 0,675 |
| `bush_b` | 1276 | 0,752 | 0,602 |
| `bush_c` | 1116 | 0,9 | 0,754 |
| `leaf_carpet` | 196 | 0,022 | 1,25 |

Reproduction, depuis la racine du dépôt :

```sh
python art/prototypes/decor/trees.py assets/models
```
