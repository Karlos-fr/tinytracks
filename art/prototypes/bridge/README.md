# Pont modulaire bois et laiton — générateur (P6.F, modélisation)

Habillage de longueur libre posé sur des rails en hauteur : les rails restent des pièces normales (`straight.glb`, `curve_r40.glb`), le pont ajoute un tablier, deux poutres latérales en treillis, une extrémité à chaque bout et une pile sous chaque extrémité. Il n'y a pas de colonne sous les travées. Style jouet en bois : bois clair et foncé, goussets, main courante et boulons en laiton. L'inspiration vient du pont à travées TrixBrix (poutres latérales en treillis, extensible travée par travée, une travée par droit de 16 studs) ; aucun fichier, nom ni visuel de cette marque n'est repris.

## Ressources

| Fichier | Rôle | Triangles |
|---|---|---|
| `assets/models/bridge_span.glb` | travée droite, habille un `rail.straight` (2 unités) | 1 012 |
| `assets/models/bridge_span_curve_r40.glb` | travée courbe, habille un `rail.curve_r40` (R = 5, 22,5°) | 1 428 |
| `assets/models/bridge_end.glb` | extrémité : montant d'about, capuchon laiton, aile inclinée, sommier | 280 |
| `assets/models/bridge_pier_foot.glb` | pied de pile, 4 plaques | 132 |
| `assets/models/bridge_pier_storey.glb` | élément d'étage, 40 plaques (dix assises et un bandeau laiton) | 484 |
| `assets/models/bridge_pier_element.glb` | élément de fût, 4 plaques | 44 |
| `assets/models/bridge_pier_shim.glb` | cale, 1 plaque | 44 |
| `assets/models/bridge_pier_cap.glb` | chapiteau, 4 plaques | 396 |

| Ressource | Valeur |
|---|---|
| Origine | modèles originaux TinyTracks produits par `generate.py` (fonctions `span`, `bridge_end`, `pier_element`, `compose`) ; aucune géométrie externe ; tracés des rails repris de `art/prototypes/p203/generate.py` (`straight`, `curve`, `frame`), qui est importé et non copié |
| Paramètres | constantes en tête de `generate.py` ; longueur du droit, rayon et angle de la courbe lus dans `assets/rail_catalog.json`, dont les ports sont contrôlés comme dans p203 |
| Matières glTF | `wood` #c9a27e (métal 0, rugosité 0,7) ; `wood_dark` #a8784f (0 ; 0,7) ; `brass` #d9a957 (0,8 ; 0,35) ; `brass_dark` #a87a3e (0,8 ; 0,45), la même palette que les supports P6.E ; un nœud par matière |
| Licence | modèles 3D originaux : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; le script générateur relève de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

## Repères

Les unités et les axes sont ceux du kit : 1 unité = 64 mm = 8 studs, 1 plaque = 0,05 unité, X/Z au sol, Y vers le haut.

- **Travées** : même repère que le rail habillé. L'origine est au port d'entrée, sur l'axe de la voie, et **y = 0 est le dessous des traverses**. Une travée se dessine donc avec la pose du rail, la hauteur étant celle du dessous de ses traverses (altitude A plaques → y = A × 0,05). La voie part vers -Z ; la travée courbe tourne vers +X comme `curve_r40.glb`.
- **Section** : platelage de bois clair de |x| ≤ 0,77, dessus à y = 0 et épaisseur 0,06 ; deux longerons foncés en x = ±0,45, dont le dessous est à **y = -0,15 (3 plaques, `DECK_PLATES`)**. Les poutres vont de |x| = 0,66 à 0,75 : membrure basse de -0,03 à 0,06, membrure haute de 0,31 à 0,39 et main courante laiton jusqu'à **0,405**. Les montants et diagonales vont de |x| = 0,67 à 0,74. Les goussets laiton et leurs boulons carrés sont sur la face extérieure (|x| ≤ 0,768).
- **Extrémité** : elle est dans le repère d'un port, **pont vers -Z, extrémité hors du pont, en z ∈ [0 ; 0,288]**. Au port d'entrée de la première travée, on la pose avec la pose de ce port. Au port de sortie de la dernière travée, on utilise la pose de ce port tournée de 180° autour de Y : l'extrémité pointe alors vers l'extérieur du pont. Le sommier (|x| ≤ 0,77, y de -0,15 à 0, z de 0 à 0,28) passe sous la pièce voisine, dont il porte la demi-traverse. Ses ailes (|x| ≥ 0,67) restent hors du gabarit et des traverses (|x| ≤ 0,5).
- **Éléments de pile** : l'origine est au bas de l'élément, sur l'axe de la pile ; X est perpendiculaire à la voie et Z la suit. La pile se pose **centrée sur le port** de chaque extrémité, avec l'orientation de la voie et son pied au sol (y = 0). Son chapiteau (|z| ≤ 0,29) porte en même temps le bout du tablier (z < 0) et le sommier (z > 0).

## Enchaînement des travées

- Les éléments continus (platelage, longerons, membrures, main courante) sont extrudés exactement d'un port à l'autre. Leurs faces de bout sont planes, perpendiculaires à la tangente et situées dans le plan du port : deux travées raccordées forment une poutre continue, sans trou ni recouvrement.
- **Demi-montants** : il y a quatre panneaux par travée et un montant à chaque nœud (tous les 0,5 unité sur le droit). Aux deux ports, le montant (épaisseur 0,06) et ses goussets sont coupés de moitié, comme les demi-traverses des rails. Deux travées raccordées forment donc un seul montant entier, sans doublon. Aux nœuds des ports, chaque demi-gousset ne porte qu'un boulon, côté intérieur.
- **Diagonales en V (Warren)** : le panneau pair va du bas vers le haut, le panneau impair du haut vers le bas. Le motif est symétrique et commence en bas à chaque port, donc le V reste continu d'une travée à l'autre (droit-droit, droit-courbe, courbe-courbe). Chaque diagonale reste dans son panneau.
- Le générateur vérifie, matière par matière, que les sommets des faces de coupe coïncident à 1e-7 près pour les enchaînements droit-droit, courbe-droit, droit-courbe et courbe-courbe. Il vérifie aussi que rien ne déborde des plans des ports et qu'il y a exactement deux demi-montants et trois montants entiers par poutre.

## Pile : règle de composition

Pour un pont dont les traverses sont à l'altitude **A** plaques, la hauteur de la pile est **H = A − 3** (`pier_height`) : le dessus du chapiteau est à H × 0,05, sous les longerons et le sommier. Règle `compose(H)`, à reprendre à l'identique en C++ :

1. Si H < 8, aucune pile n'est possible : le pont doit être refusé (altitude des rails inférieure à 11 plaques).
2. Sinon : le pied (4 plaques) est à la base 0, puis vient R = H − 8 plaques de fût :
   - R // 40 éléments d'étage (40 plaques),
   - puis (R % 40) // 4 éléments de fût (4 plaques),
   - puis R % 4 cales d'une plaque,
   - empilés dans cet ordre ; ensuite vient le chapiteau (4 plaques) à la base H − 4, dont le dessus est à H plaques.
3. La base de chaque élément est la somme des hauteurs des éléments placés en dessous, multipliée par 0,05.

Exemples : A = 40 → H = 37 → pied, 7 éléments, 1 cale, chapiteau. A = 80 → H = 77 → pied, 1 étage, 6 éléments, 1 cale, chapiteau. Le générateur vérifie toutes les hauteurs de 1 à 320 plaques : rien en dessous de 8 ; au-delà, des éléments jointifs dont la somme fait exactement H, le dessus du chapiteau à H × 0,05 à 1e-12 près et au plus 3 cales. La pile la plus haute compte au plus 20 éléments. L'élément d'étage est formé de dix assises identiques aux éléments de fût : un fût mixte reste donc régulier.

**Empreinte au sol** (pied) : |x| ≤ 0,84 et |z| ≤ 0,32, soit 1,68 × 0,64 unité. Fût : |x| ≤ 0,72 et |z| ≤ 0,20. Chapiteau : |x| ≤ 0,80 et |z| ≤ 0,29 (boulons compris).

## Gabarit

Les poutres sont à 0,66 de l'axe au-dessus du haut des rails. Pour la vérification, chaque véhicule est approché par sa boîte englobante (`loco_diesel`, `wagon_container`, `wagon_open`) et le bogie commun par la sienne. Sur un droit, le gabarit est de 0,407 (bogie), soit une **marge de 0,253**. En courbe R40, la caisse sort de (L² − c²)/(2R) aux bouts et rentre de c²/(2R) au milieu : le gabarit atteint 0,601 (conteneur) et la marge tombe à **0,059**. C'est la courbe qui fixe l'écartement des poutres, et la section doit être la même partout pour que droits et courbes s'enchaînent. La hauteur des poutres (0,405 au-dessus du dessous des traverses) masque les bogies, mais laisse voir la caisse.

## Courbes

`bridge_span_curve_r40.glb` habille une courbe R40 avec le tracé `curve` de p203. Les éléments continus y sont extrudés par pas de 4,5° au plus (5 segments), et les montants sont aux quarts de la longueur développée. Pour un autre rayon ou un autre angle, il suffit d'appeler `span(path, length)` avec le tracé correspondant. Les aiguillages et les croisements ne sont pas habillés.

## Reproduction

Depuis la racine du dépôt, avec les versions épinglées de `tools/requirements-linux-assets.txt` (numpy, scipy, trimesh, shapely) :

```sh
python art/prototypes/bridge/generate.py assets/models
```

Options : `--catalog` (catalogue des rails) et `--vehicles` (dossier des GLB du matériel roulant pour le contrôle de gabarit). Le script vérifie la composition des piles, l'étanchéité et l'orientation de chaque nœud, les ports du catalogue, l'enchaînement des travées, le gabarit, les hauteurs et empreintes des éléments de pile et les budgets (moins de 1 500 triangles par travée, moins de 600 par extrémité ou élément de pile). Il exporte ensuite les normales plates, avec des sommets propres à chaque face comme `facet` de p203, puis relit chaque GLB. Deux générations successives produisent des fichiers identiques octet pour octet.

## Style tb (briques grises)

Seconde modélisation, plus proche d'un pont ferroviaire en briques : plastique gris bleuté foncé, accents gris clair, treillis à membrures et diagonales épaisses et rectilignes, extrémités et piles en assises visibles. Inspiration géométrique seulement : aucun nom, logo, marquage, tenon ni visuel de marque n'est repris.

```sh
python art/prototypes/bridge/generate.py --style tb assets/models
```

**Remplacement direct** : mêmes huit fichiers avec le préfixe `bridge_tb_` (`bridge_tb_span`, `bridge_tb_span_curve_r40`, `bridge_tb_end`, `bridge_tb_pier_foot`, `bridge_tb_pier_storey`, `bridge_tb_pier_element`, `bridge_tb_pier_shim`, `bridge_tb_pier_cap`). Sont strictement identiques : repères et origines, ports et tracés p203, `DECK_PLATES` = 3 (dessous à −0,15, dessus du platelage à 0), section des poutres de |x| = 0,66 à 0,75, sommet à 0,405, quatre panneaux, demi-montants aux ports et motif en V, hauteurs des éléments de pile, règle `compose`, `pier_height` = A − 3 et refus sous 11 plaques. Le générateur applique au style tb toutes les vérifications du style bois (composition, étanchéité, ports, enchaînements droit-droit, courbe-droit, droit-courbe et courbe-courbe à 1e-7, gabarit, hauteurs, empreintes, budgets, relecture) et vérifie en plus que la boîte englobante de chaque élément tb est incluse dans celle de l'élément bois homologue.

| Fichier | Contenu | Triangles |
|---|---|---|
| `bridge_tb_span.glb` | platelage et longerons gris foncé ; membrure basse de −0,05 à 0,09, membrure haute de 0,29 à 0,39, couvre-joint gris clair jusqu'à 0,405 (\|x\| de 0,665 à 0,745) ; montants de 0,08 le long de la voie (0,04 aux ports) ; diagonales de 0,10 ; plaques de nœud gris clair sans boulons sur la face extérieure (\|x\| ≤ 0,758) | 628 |
| `bridge_tb_span_curve_r40.glb` | même section sur la courbe R40 | 1 044 |
| `bridge_tb_end.glb` | sommier d'une brique (3 plaques, de −0,15 à 0) ; montant d'about de trois assises de 3 plaques (0 à 0,45) sous un couvre-joint gris clair (0,45 à 0,475) ; mur en aile en deux gradins d'une brique ; plaque gris clair sur la face d'about ; z ∈ [0 ; 0,288] | 376 |
| `bridge_tb_pier_foot.glb` | deux plaques en retrait (0,84 × 0,32 puis 0,79 × 0,27) et une assise de fût | 108 |
| `bridge_tb_pier_storey.glb` | dix assises de 4 plaques et un bandeau gris clair en haut d'étage | 244 |
| `bridge_tb_pier_element.glb` | une assise de 4 plaques | 20 |
| `bridge_tb_pier_shim.glb` | une assise d'1 plaque | 20 |
| `bridge_tb_pier_cap.glb` | assise de fût, bandeau gris clair, chapiteau de \|x\| ≤ 0,80, \|z\| ≤ 0,28 | 108 |

Gabarit mesuré par le générateur : poutres à 0,660, marge de **0,253** sur le droit et de **0,059** en courbe R40, comme le style bois. Les assises de pile font 4 plaques (une par élément) pour la même raison que les colonnes de supports : la base des éléments vaut 4 + 4k plaques, et un joint tous les 3 plaques ne tomberait pas au même endroit dans un GLB partagé. Chaque assise a un chanfrein supérieur de 0,01 qui dessine le joint ; l'empilement reste régulier quelle que soit la composition. Seule l'extrémité, qui n'est pas empilée, utilise de vraies assises de 3 plaques.

| Matière glTF | Couleur | Métal | Rugosité | Usage |
|---|---|---|---|---|
| `plastic_dark` | #595d60 | 0 | 0,45 | platelage, longerons, membrures, montants, diagonales, sommier, assises, chapiteau |
| `plastic_light` | #a0a5a9 | 0 | 0,45 | couvre-joints, plaques de nœud, bandeaux de pile, plaque d'about |

Différences assumées avec le style bois : la membrure basse descend à −0,05 au lieu de −0,03 (toujours au-dessus du dessous du tablier) ; le montant d'about part de y = 0 sur le sommier au lieu de −0,03 ; pas de boulons ni de fleuron au-dessus du capuchon. Toutes les boîtes englobantes restent incluses dans celles du style bois.

| Ressource | Valeur |
|---|---|
| Origine | modèles originaux TinyTracks produits par `generate.py --style tb` (fonctions `span_tb`, `bridge_end_tb`, `pier_element_tb`, `course_block`, `side_section_tb`) ; inspiration géométrique d'un pont ferroviaire en briques à travées, aucune géométrie, aucun nom ni visuel externe ; tracés p203 importés |
| Paramètres | constantes communes, plus `TB_CHAMFER`, `TB_BOTTOM_CHORD`, `TB_TOP_CHORD`, `TB_TOP_TILE`, `TB_TILE_IN`, `TB_TILE_OUT`, `TB_POST_DEPTH`, `TB_DIAGONAL_DEPTH`, `TB_NODE_HALF`, `TB_NODE_THICKNESS`, `TB_COURSE`, `TB_PIER_BEVEL` |
| Licence | modèles 3D originaux : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; le script générateur relève de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

Sans `--style`, le générateur produit le style bois, octet pour octet identique aux fichiers versionnés. Le journal du style tb affiche les noms d'éléments communs (`bridge_span`…) ; les fichiers écrits portent bien le préfixe `bridge_tb_`.

## Reste à faire (P6.F, après P6.C)

- Commande pont ou viaduc sur une sélection de rails en hauteur ; pose des travées sur les droits et les courbes R40, des extrémités aux deux ports libres de la sélection, et des piles de hauteur `A − 3`.
- Supports automatiques P6.E : les supprimer sous les raccords internes du pont et sous les deux ports d'extrémité, où les piles les remplacent. Décider du cas des pièces non habillables (aiguillage, croisement, rampe) dans une sélection.
- Refuser un pont quand A < 11 plaques, et refuser une pile posée sur une voie inférieure (comme les supports).
- Recette en jeu : lecture sous le flou et l'éclairage du pipeline, et passage des trains en courbe.
