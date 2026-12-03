# Pont modulaire bois et laiton — générateur (P6.F, modélisation)

Habillage de longueur libre posé sur des rails en hauteur : les rails restent des pièces normales (`straight.glb`, `curve_r40.glb`), le pont ajoute un tablier, deux poutres latérales en treillis, une extrémité à chaque bout et une pile sous chaque extrémité. Il n'y a pas de colonne sous les travées. Style jouet en bois : bois clair et foncé, goussets, main courante et boulons en laiton. L'inspiration vient du pont à travées TrixBrix (poutres latérales en treillis, extensible travée par travée, une travée par droit de 16 studs) ; aucun fichier, nom ni visuel de cette marque n'est repris.

## Ressources

| Fichier | Rôle | Triangles |
|---|---|---|
| `assets/models/bridge_span.glb` | travée droite, habille un `rail.straight` (2 unités) | 1 012 |
| `assets/models/bridge_span_curve_r40.glb` | travée courbe, habille un `rail.curve_r40` (R = 5, 22,5°) | 1 428 |
| `assets/models/bridge_span_curve_r56.glb` | travée courbe, habille un `rail.curve_r56` (R = 7, 22,5°, P6.H) | 1 428 |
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

Exemples : A = 40 → H = 37 → pied, 7 éléments, 1 cale, chapiteau. A = 80 → H = 77 → pied, 1 étage, 7 éléments, 1 cale, chapiteau. Le générateur vérifie toutes les hauteurs de 1 à 320 plaques : rien en dessous de 8 ; au-delà, des éléments jointifs dont la somme fait exactement H, le dessus du chapiteau à H × 0,05 à 1e-12 près et au plus 3 cales. La pile la plus haute compte au plus 20 éléments. L'élément d'étage est formé de dix assises identiques aux éléments de fût : un fût mixte reste donc régulier.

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

## Style tb (pont à treillis traversant gris)

Seconde modélisation inspirée de la géométrie d'un pont jouet à treillis traversant à quatre travées : deux grandes poutres latérales en treillis nettement plus hautes que le train, qui roule **dans** le pont ; forme en trapèze (membrure basse sur toute la longueur, membrure haute plus courte, montants d'extrémité inclinés) ; contreventement supérieur ; profilés plats réguliers façon poutres Technic, dont les trous sont suggérés par de petites pastilles sombres. Plastique gris bleuté foncé, appuis gris clair. Inspiration géométrique seulement : aucun nom, logo, marquage, tenon ni visuel de marque n'est repris.

```sh
python art/prototypes/bridge/generate.py --style tb assets/models
```

### Forme

- **Un panneau de treillis par rail habillé** (2 unités sur un droit, 1,963 sur une courbe R40) : un pont de 4 droits a 4 panneaux.
- **Membrure basse** sur toute la longueur, de y = −0,05 à 0,075, |x| de 0,66 à 0,785 ; **membrure haute** de y = 2,07 à 2,195, même largeur. Profilés de 0,125 (1 stud).
- **Panneau courant** : demi-montant vertical à chaque port (0,0625 le long de la voie, deux panneaux raccordés forment un montant entier de 0,125), deux diagonales en V du nœud haut de chaque port au nœud bas du milieu ; enchaînés, les panneaux donnent un treillis Warren à montants (|\/|\/|).
- **Panneau d'about** : montant incliné (environ 49° sur un droit) du pied, au port d'about, jusqu'au nœud haut du port de raccord ; suspente verticale au milieu jusque sous le montant incliné ; diagonale du nœud bas du milieu au nœud haut de raccord ; tronçon de membrure haute au nœud de raccord ; appui gris clair sous le pied (y de −0,15 à −0,048, 0,2 le long de la voie).
- **Pont d'un seul rail** : deux montants inclinés jusqu'à 0,5 des ports, membrure haute de 1,0 entre eux, un montant vertical sous chaque bout et un V vers le milieu, deux appuis.
- **Contreventement supérieur** : traverse entre les membrures hautes à chaque nœud haut (dessous à y = 2,07, coupée de moitié aux ports de raccord) et croix de Saint-André dans chaque panneau courant et dans le pont d'un seul rail (les panneaux d'about n'ont que la traverse du nœud de raccord).
- **Tablier** : plaque de |x| ≤ 0,70, de −0,06 à 0 (dessous des traverses), deux longerons en x = ±0,45 et entretoises jusqu'à |x| = 0,775 au milieu de chaque panneau et aux ports de raccord (demi-entretoises), dessous à **−0,15** (`DECK_PLATES` = 3, inchangé).
- **Pastilles** : pyramides basses sombres (saillie 0,004, côté 0,044) au pas de 0,125 sur la face extérieure des membrures, des montants (demi-pastilles coupées dans le plan des ports), des diagonales et des montants inclinés.
- **Courbes** : les éléments continus suivent l'arc par segments de corde de 4,5° au plus, comme le style bois ; les diagonales et montants inclinés sont découpés en tronçons de 4,5° au plus, faute de quoi une barre rectiligne sur 11° rentrerait de 0,027 vers la voie côté extérieur (flèche) et la marge de gabarit tomberait sous 0,05.

### Interface d'enchaînement pour le C++

Tous les panneaux se posent **avec la pose du rail habillé** (même repère que `straight.glb` ou `curve_r40.glb` : origine au port 0, y = 0 au dessous des traverses, voie vers −Z, courbe vers +X). Aucune rotation supplémentaire n'est nécessaire, y compris pour un rail posé à l'envers (courbe à gauche).

| Fichier | Rôle | Ports de raccord | Triangles |
|---|---|---|---|
| `bridge_tb_span.glb` | panneau courant sur un droit | 0 et 1 | 1 504 |
| `bridge_tb_span_end.glb` | panneau d'about, montant incliné au **port 0** du rail | 1 | 1 240 |
| `bridge_tb_span_exit.glb` | panneau d'about, montant incliné au **port 1** du rail | 0 | 1 240 |
| `bridge_tb_span_single.glb` | pont d'un seul droit, deux montants inclinés | aucun | 1 852 |
| `bridge_tb_span_curve_r40.glb` | panneau courant sur une courbe R40 | 0 et 1 | 1 952 |
| `bridge_tb_span_curve_r40_end.glb` | about au port 0 de la courbe | 1 | 1 608 |
| `bridge_tb_span_curve_r40_exit.glb` | about au port 1 de la courbe | 0 | 1 608 |
| `bridge_tb_span_curve_r40_single.glb` | pont d'une seule courbe | aucun | 2 236 |
| `bridge_tb_span_curve_r56.glb`, `_end`, `_exit`, `_single` | mêmes panneaux sur une courbe R56 (P6.H) | comme la R40 | 2 120, 1 740, 1 740, 2 436 |
| `bridge_tb_pier_foot`, `_storey`, `_element`, `_shim`, `_cap` | piles en assises de briques, inchangées (octet pour octet) | — | 108, 244, 20, 20, 108 |

**Règle de choix** pour chaque rail habillé d'un pont (suite connexe de droits et de courbes R40) : un port du rail est « about » s'il n'est pas raccordé à un autre rail habillé du même pont.

- aucun port about → panneau courant ;
- port 0 seul about → `_end` ; port 1 seul about → `_exit` ;
- deux ports about (pont d'un seul rail) → `_single`.

Le choix dépend donc des ports du rail, pas du sens de parcours. Sur un droit, `_exit` est exactement `_end` tourné de 180° autour de Y au port 1 (vérifié par le générateur) ; il est fourni pour que la règle soit la même sur les courbes, où ce n'est pas le cas. **`bridge_tb_end.glb` n'existe plus** : le pied du montant incliné et son appui sont dans le panneau d'about, et le chapiteau de pile (|z| ≤ 0,29) porte à la fois le bout du tablier et le rail voisin. Les piles restent posées centrées sur chaque port about, hauteur `pier_height` = A − 3 et règle `compose` inchangées (refus sous 11 plaques).

### Vérifications

Le générateur contrôle pour les huit panneaux : étanchéité et orientation de chaque nœud de matière, aucun débord au-delà des plans des ports, dessus du tablier à y = 0 et dessous à −0,15, demi-montants exactement aux ports de raccord (aucun aux ports about), budget de **2 500 triangles**. Il vérifie les **64 raccords possibles** (8 ports de raccord × 8, droits et courbes, panneaux courants et d'about, raccords sortie-entrée et retournés sortie-sortie ou entrée-entrée) : les sommets des faces de coupe coïncident matière par matière à 1e-7 près. Les diagonales et montants inclinés s'arrêtent à l'intérieur des demi-montants : seuls les éléments extrudés et les demi-pastilles touchent le plan d'un port.

**Gabarit**, mesuré sur des points répartis sur toutes les faces (et non sur les seuls sommets) avec les boîtes englobantes de `loco_diesel`, `wagon_container`, `wagon_open` et du bogie, en même modèle balayé que le style bois :

| Pièce | Largeur libre à l'axe | Gabarit balayé | Marge latérale | Gabarit vertical au-dessus du haut du rail | Marge au-dessus des véhicules |
|---|---|---|---|---|---|
| droits (4 variantes) | 0,670 | 0,407 (0,601 avec le balayage de courbe) | 0,263 (0,069) | 1,970 (126 mm) | 0,892 |
| courbe R40 courante | 0,665 | 0,601 | 0,064 | 1,970 | 0,892 |
| courbe R40 `_end` / `_exit` | 0,663 | 0,601 | 0,061 | 1,970 | 0,892 |
| courbe R40 `_single` | 0,667 | 0,601 | 0,065 | 1,970 | 0,892 |

Le haut du matériel roulant est à y = 1,178 (locomotive). Marges exigées : 0,05 en largeur (`VEHICLE_MARGIN`), 0,3 en hauteur (`TB_VERTICAL_MARGIN`). La largeur libre est fixée par la face intérieure des montants (0,67) ; les membrures commencent à 0,66 mais restent sous le haut du rail ou au-dessus du gabarit. Les piles sont contrôlées comme dans le style bois et incluses dans les boîtes englobantes des piles bois.

**Encombrement** : |x| ≤ 0,789 (pastilles comprises), y de −0,15 à 2,195.

| Matière glTF | Couleur | Métal | Rugosité | Usage |
|---|---|---|---|---|
| `plastic_dark` | #595d60 | 0 | 0,45 | membrures, montants, diagonales, contreventement, tablier, longerons, entretoises, piles |
| `plastic_light` | #a0a5a9 | 0 | 0,45 | appuis des montants inclinés, bandeaux de pile |
| `plastic_hole` | #383b3e | 0 | 0,6 | pastilles qui suggèrent les trous des profilés |

| Ressource | Valeur |
|---|---|
| Origine | modèles originaux TinyTracks produits par `generate.py --style tb` (fonctions `truss_panel`, `truss_single`, `truss_deck`, `top_cross`, classe `TrussBuilder`, `pier_element_tb`, `course_block`) ; inspiration géométrique d'un pont jouet à treillis traversant, aucune géométrie, aucun nom ni visuel externe ; tracés p203 importés |
| Paramètres | constantes communes, plus `TB_MEMBER`, `TB_GIRDER_OUT`, `TB_POST_IN`, `TB_POST_OUT`, `TB_BOTTOM_CHORD`, `TB_TOP_CHORD`, `TB_TOP_STRUT`, `TB_TOP_BRACE`, `TB_BRACE_WIDTH`, `TB_SINGLE_INSET`, `TB_SHOE_LENGTH`, `TB_HOLE_PITCH`, `TB_HOLE_HALF`, `TB_HOLE_PROTRUSION`, `TB_SPAN_BUDGET`, `TB_VERTICAL_MARGIN`, `RAIL_TOP`, `TB_PIER_BEVEL` |
| Licence | modèles 3D originaux : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; le script générateur relève de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

Les assises de pile font 4 plaques (une par élément) pour la même raison que les colonnes de supports : la base des éléments vaut 4 + 4k plaques. Chaque assise a un chanfrein supérieur de 0,01 qui dessine le joint.

Sans `--style`, le générateur produit le style bois, octet pour octet identique aux fichiers versionnés. Deux générations tb successives sont identiques octet pour octet. Le journal du style tb affiche les noms d'éléments sans préfixe (`bridge_span_end`…) ; les fichiers écrits portent bien le préfixe `bridge_tb_`.

## Reste à faire (P6.F, après P6.C)

- Commande pont ou viaduc sur une sélection de rails en hauteur ; pose des travées sur les droits et les courbes R40, des extrémités aux deux ports libres de la sélection (style bois) ou des panneaux `_end`, `_exit` et `_single` selon la règle de choix (style tb), et des piles de hauteur `A − 3`.
- Supports automatiques P6.E : les supprimer sous les raccords internes du pont et sous les deux ports d'extrémité, où les piles les remplacent. Décider du cas des pièces non habillables (aiguillage, croisement, rampe) dans une sélection.
- Refuser un pont quand A < 11 plaques, et refuser une pile posée sur une voie inférieure (comme les supports).
- Recette en jeu : lecture sous le flou et l'éclairage du pipeline, et passage des trains en courbe.

## Courbe R56 (P6.H, 3 décembre 2026)

Les courbes habillées sont listées dans `CURVE_PIECES` de `generate.py` (`rail.curve_r40`, puis `rail.curve_r56`) ; rayon et angle sont lus dans le catalogue, comme pour la R40. Chaque style produit ses travées R56 avec les mêmes contrôles : étanchéité, ports, raccords avec le droit, avec la courbe elle-même et avec l'autre rayon, gabarit. Le gabarit balayé, plus étroit sur la R56, laisse une marge de 0,121 (bois) et de 0,122 à 0,126 (treillis), contre 0,059 à 0,065 sur la R40. Après régénération des deux styles, tous les GLB existants sont identiques octet pour octet ; seuls les cinq fichiers R56 sont nouveaux.

## Courbes R72 à R120 (P6.J, 3 décembre 2026)

`CURVE_PIECES` liste désormais R40, R56, R72, R88, R104 et R120 : chaque style produit `bridge_span_curve_r72.glb` … `bridge_span_curve_r120.glb` (bois, 1 220 triangles) et les quatre panneaux treillis de chaque rayon (1 680 à 2 468 triangles), avec une marge de gabarit de 0,156 à 0,204. La R32 n'a pas de travée : le gabarit balayé des véhicules n'y laisse que 0,004 (bois) et 0,014 (treillis) entre les poutres, sous le minimum `VEHICLE_MARGIN` ; la commande pont la refuse comme un aiguillage. Tous les GLB existants restent identiques octet pour octet.
