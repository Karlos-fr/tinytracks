# Kit de rails TinyTracks — générateurs

Modèles originaux dont la **géométrie** suit le système de rails de jouet LEGO/TrixBrix (rayons, angles, longueurs) ; aucun fichier, nom ni visuel de ces marques n'est repris. Les paramètres sont lus depuis `assets/rail_catalog.json`, vérifié par `tools/validate_rail_catalog.py`. Les GLB produits sont versionnés dans `assets/models/` ; ces scripts ne sont relancés que lorsqu'un modèle ou le catalogue change.

## Kit P4.A (2 décembre 2026)

Échelle : 1 unité = 8 studs. Rayon « R40 » = 40 studs à l'axe de la voie, soit 5 unités.

| Pièce | Géométrie | Fichiers |
|---|---|---|
| `rail.straight` | 2 unités (16 studs) | `straight.glb` |
| `rail.curve_r40` | rayon 5, 22,5° (16 courbes par cercle) | `curve_r40.glb` |
| `rail.curve_r56` (P6.H) | rayon 7, 22,5° (16 courbes par cercle), parallèle à la R40 à 2 unités (16 studs) d'entraxe ; 2 136 triangles | `curve_r56.glb` |
| `rail.curve_r32` (P6.J) | rayon 4, 22,5° (16 par cercle), plus serrée que la R40 ; 1 776 triangles | `curve_r32.glb` |
| `rail.curve_r72`, `_r88`, `_r104`, `_r120` (P6.J) | rayons 9, 11, 13 et 15, 11,25° (32 par cercle, d'après les fiches TrixBrix), parallèles à 2 unités d'entraxe ; 1 452, 1 452, 1 632 et 1 812 triangles | `curve_r72.glb` … `curve_r120.glb` |

Les empreintes des courbes R32, R56 et R72 à R120 sont des bandes de 1 unité de large autour de l'arc, raccourcies de 0,01 unité d'arc à chaque raccord comme celle de la R40 : deux courbes raccordées ne se touchent pas, sinon la détection de chevauchement refuserait de refermer une boucle.
| `rail.turnout_r40_left` / `_right` | voie directe 4 unités (32 studs) ; branche : approche 0,3, arc R40 de 22,5°, alignement final ; sortie déviée à ±1,1206 unité | `turnout_r40_<sens>.glb`, `_diverging.glb`, `_animated.glb` |
| `rail.crossing_90` | deux voies de 2 unités se coupant en leur milieu | `crossing_90.glb` |

- **Demi-traverses** : les traverses sont réparties régulièrement (pas cible 0,5 unité, soit 4 studs) et celles des extrémités sont coupées au raccord ; deux pièces raccordées forment une seule traverse. Le droit compte ainsi 4 intervalles, comme le droit LEGO.
- **Traverses des aiguillages** : sous la partie commune, le pas suit la branche déviée ; sur la voie directe, les traverses suivantes sont réparties régulièrement jusqu'au raccord (pas de 0,40 unité en fin de pièce au lieu de 0,30 auparavant).
- **Aiguillage gauche** : symétrie exacte de l'aiguillage droit par rapport à la voie directe (maillages, ports, animation).
- **Évitement** : un aiguillage suivi d'une courbe R40 inverse ramène une voie parallèle à 1,5012 unité (12 studs) de la voie directe.
- **Croisement** : voie principale continue, rails de la voie croisée interrompus au droit des rails principaux (vide de 0,14 unité : tête du rail et deux ornières de 3 mm), centre vide comme sur les croisements TrixBrix : les traverses voisines du centre forment un cadre en « # », celles de la voie croisée étant raccourcies pour s'arrêter contre les traverses principales.
- **Section de voie (P4.A2)** : écartement de 40 mm entre axes des rails, soit 5 studs et 0,625 unité ; traverses de 64 mm (8 studs, 1 unité), épaisses de 16 mm le long de la voie (2 studs, 0,25 unité), espacées de 32 mm (4 studs) ; les demi-traverses d'extrémité font 8 mm. Sources : page « Track Geometry » et schéma des cotes de L-Gauge (l-gauge.org), fichiers LDraw officiels 53401 et 53400 (library.ldraw.org). Le profil du rail (tête de 0,036 unité, soit environ 2,3 mm) est conservé ; la longueur de 64 mm et l'épaisseur de 16 mm des traverses sont confirmées par les sous-pièces LDraw 53401s01 et 53401s02 (le « 6 studs wide » du nom LDraw désigne les six rangées de tenons). Les tenons des traverses ne sont pas modélisés.
- **Cœur des aiguillages** : avec cet écartement, le rail intérieur de la branche croise la voie directe dans l'alignement qui suit l'arc ; `frog_position` de `tools/validate_rail_catalog.py`, partagé par le générateur, traite les deux cas.

## Rampe P6.D (2 décembre 2026)

| Ressource | Valeur |
|---|---|
| Identifiant | `rail.ramp` |
| Fichier | `assets/models/ramp.glb` (908 triangles ; matières `tie`, `chair`, `rail`) |
| Origine | modèle original TinyTracks, produit par `generate.py` comme les autres pièces du catalogue (fonctions `ramp_rise`, `ramp`, `cut_convex`, `cut_rail`, `verify_ramp`) ; aucune géométrie externe |
| Paramètres | lus dans `assets/rail_catalog.json` : longueur en plan `geometry.length` = 2 unités (16 studs), montée `routes[0].rise_plates` = 4 plaques (égale à `altitude_plates` du port `exit`) de `PLATE_HEIGHT` = 0,05 unité (constante du validateur partagé `tools/validate_rail_catalog.py`), soit 0,2 unité et une pente de 10 % ; section de voie lue dans `defaults`, comme le droit |
| Licence | modèle 3D original : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; le script générateur relève de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Repère** : identique à `rail.straight`. Port de départ (`entry`, bas) à l'origine, haut des rails à y = 0,1 ; la voie part vers -Z et le port d'arrivée (`exit`, haut) est en (0, -2) au sol, haut des rails à y = 0,3. Y vers le haut. Une rampe retournée sert de descente.
- **Inclinaison** : la voie d'un droit de longueur développée √(2² + 0,2²) ≈ 2,00998 est tournée de atan(0,1) ≈ 5,71° autour du haut des rails au départ. Traverses et patins sont perpendiculaires à la pente, les rails la suivent ; le profil vertical est linéaire. Les traverses sont avancées le long de la pente pour que le milieu de leur épaisseur tombe à l'aplomb de z = 0, -0,5, -1, -1,5, -2, comme sur le droit.
- **Raccords** : rails, demi-traverses et demi-patins d'extrémité sont coupés par les plans verticaux z = 0 et z = -2. Deux rampes successives reforment exactement une traverse et ses patins (faces de coupe identiques, sans rainure). À la jonction avec un droit, la traverse est coudée ; la face coupée de la rampe est à 0,0003 unité sous le dessus de la demi-traverse du droit et descend à y = -0,0005 au pied (cisaillement de la coupe verticale), et la section du rail coupée verticalement diffère de celle du droit d'au plus 0,0003 unité au patin. Le haut des rails coïncide exactement aux deux ports. Contrairement au droit, la face de coupe des demi-traverses de la rampe n'est pas chanfreinée.
- **Sans supports** : la rampe ne porte pas de colonnes ; elles seront ajoutées automatiquement (P6.E).
- **Catalogue** : `rail.ramp` est un droit (`family` = `straight`) dont la route monte de l'entrée vers la sortie. Le générateur reconnaît une rampe à son dénivelé non nul (`ramp_rise`) et la produit dans sa boucle principale ; les ports exportés sont comparés au catalogue en plan **et en altitude** (`verify_export_ports` de `catalog_source.py`, relative au port d'entrée).

## Aiguillages simples N5.1 (4 décembre 2026)

| Ressource | Valeur |
|---|---|
| Identifiants | `rail.turnout_r32_left` / `_right`, `rail.turnout_r56_*`, `rail.turnout_r72_*`, `rail.turnout_r88_*`, `rail.turnout_r104_*`, `rail.turnout_r120_*` (le R40 est inchangé) |
| Fichiers | `assets/models/turnout_r<rayon>_<sens>.glb`, `_diverging.glb` et `_animated.glb` (36 GLB) |
| Identifiants (N6.6) | `rail.crossing_45` (45°), `rail.crossing_22` (22,5°), `rail.crossing_long_90` (90° long), `rail.crossing_star` (étoile à quatre voies) ; le 90° court reste `rail.crossing_90` du kit P4.A |
| Fichiers (N6.6) | `assets/models/crossing_45.glb`, `crossing_22.glb`, `crossing_long_90.glb`, `crossing_star.glb` (4 GLB, 446 560 octets) |
| Identifiants (N6.7) | `rail.crossing_curve_r40` / `_r56` (courbe sur voie droite) ; `rail.crossing_arcs_r40` / `_r56` (deux arcs qui se coupent) |
| Fichiers (N6.7) | `assets/models/crossing_curve_r40.glb`, `crossing_curve_r56.glb`, `crossing_arcs_r40.glb`, `crossing_arcs_r56.glb` (4 GLB, 352 800 octets) |
| Identifiants (N6.8) | `rail.close_turnout_r40_left` / `_right`, `rail.close_three_way_r40`, `rail.close_crossover_r40_left` / `_right` (entraxe réduit) |
| Fichiers (N6.8) | `<stem>.glb`, `_diverging.glb`, `_animated.glb`, et `_diverging_right.glb` pour le triple (16 GLB, 1 444 852 octets) |
| Identifiant (N6.9) | `rail.uncoupler` (section de dételage, famille `straight`, `geometry.uncoupler` = `true`) |
| Fichier (N6.9) | `assets/models/uncoupler.glb` (1 GLB, 20 984 octets, 368 triangles) : droit de 2 unités produit par `network_kit.py` (`export_uncoupler`) et plaque orange de 0,46 × 1,2 entre les files avec trois chevrons sombres |
| Origine | modèles originaux TinyTracks produits par `animate_turnout.py`, le même générateur que l'aiguillage R40 ; aucune géométrie externe |
| Paramètres | entrées du catalogue écrites par `turnout_catalog.py --kinds simple` : approche `lead` 0,3, arc du rayon de la courbe du même nom sur son angle (22,5° pour R32 et R56, 11,25° pour R72 à R120), alignement final `tail` calculé pour que la sortie déviée tombe sur z = -`main_length` ; voie directe 4 unités (R32), 6 (R56) ou 8 (R72 à R120), multiple de 2 pour se raccorder aux droits ; `toe` 0,4, `heel` 1,6, `frog_half` 0,3 comme le R40 |
| Sorties déviées | à 1,2030 (R32), 1,7843 (R56), 1,3553 (R72), 1,3161 (R88), 1,2769 (R104) et 1,2378 (R120) unité de la voie directe, au cap de la courbe du même rayon : une courbe du même rayon et du même sens prolonge la branche |
| Triangles | par pose, après l'allègement N5 : 2 540 (R32, 84 Ko), 3 244 (R56), 3 284 (R72), 3 268 (R88), 3 192 (R104), 3 196 (R120), de 118 à 126 Ko ; `_animated.glb` réduit aux nœuds mobiles : 896 triangles, 35 Ko ; 36 GLB, 3,12 Mo (15,48 Mo avant allègement) |
| Licence | modèles 3D originaux : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; les scripts générateurs relèvent de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Catalogue** : `turnout_catalog.py` calcule les entrées (ports, routes, empreinte en bandes de 1 unité autour de chaque route, raccourcies de 0,01 aux raccords) et les fait valider par `tools/validate_rail_catalog.py` avant d'écrire `assets/rail_catalog.json` ; les longueurs de voie directe garantissent un écart d'au moins 1,1 unité entre les deux sorties.
- **Reproduction** : `python art/prototypes/p203/turnout_catalog.py --kinds simple` puis `python art/prototypes/p203/animate_turnout.py assets/models --catalog assets/rail_catalog.json`. Régénération du 4 décembre 2026 : les six GLB R40 sont identiques octet pour octet à ceux du dépôt.
- **Allègement** (4 décembre 2026) : voir « Allègement des modèles N5 » ci-dessous ; les aiguillages R40 d'origine (`LEGACY` de `animate_turnout.py`) gardent leur finesse et leurs octets.

## Variantes d'aiguillages N5.2 à N5.5 (4 décembre 2026)

| Ressource | Valeur |
|---|---|
| Identifiants | symétriques `rail.turnout_wye_r32`, `_r40`, `_r56` ; courbes `rail.turnout_curved_r56_r40_<sens>`, `_r72_r56_`, `_r88_r72_`, `_r104_r88_`, `_r120_r104_` (gauche et droit) ; triple `rail.turnout_three_way_r40` ; communications `rail.crossover_r40_left` / `_right` |
| Fichiers | `assets/models/<stem>.glb` (pose de repos, état `straight`), `_diverging.glb`, `_animated.glb` ; pour le triple `turnout_three_way_r40.glb` (tout droit), `_left.glb` (`diverging`), `_right.glb` (`diverging_right`) et `_animated.glb` (tout droit → gauche) ; 49 GLB, 6,38 Mo au total après l'allègement N5 (42,8 Mo avant) |
| Origine | modèles originaux TinyTracks produits par le nouveau `turnout_kit.py` ; la communication assemble deux aiguillages R40 de `animate_turnout.py` (le second tourné d'un demi-tour au milieu de la diagonale) et deux droits ; aucune géométrie externe |
| Paramètres | entrées du catalogue écrites par `turnout_catalog.py --kinds wye,curved,three_way,crossover` ; routes et ports donnés par `turnout_layout` de `tools/validate_rail_catalog.py`. Symétrique : chaque branche tourne d'un pas (11,25°) au rayon de la courbe, sorties à z = -4. Courbe : quart de cercle extérieur (rayon de la courbe) et quart de cercle intérieur du rayon voisin (2 unités de moins) suivi d'un droit de 2 unités, sorties concentriques ; talon des lames reculé là où les deux files sont écartées de 0,06 unité (1,6 à 3,5). Triple : branches de l'aiguillage R40 de part et d'autre d'une voie directe de 4 unités. Communication : entraxe 2, longueur 8, diagonale de deux arcs R40 de 22,5° |
| Triangles | par pose, après l'allègement N5 : 1 960 / 1 948 / 2 020 (symétriques, 64 à 66 Ko), 6 312 à 8 828 (courbes, 172 à 265 Ko), 3 496 (triple, 100 Ko), 5 692 (communications, 185 Ko) ; avant : 4 640 / 4 628 / 4 724, 16 100 à 24 540, 8 588 et 14 404 |
| Licence | modèles 3D originaux : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; les scripts générateurs relèvent de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Construction** (`turnout_kit.py`) : les deux files extérieures sont continues ; les autres files commencent par une lame (pointe `toe`, talon `heel`) appliquée contre la file extérieure quand sa route est commandée et écartée sinon ; sur le triple, la seconde lame d'un même côté est décalée de 0,3 unité. Là où deux files intérieures se croisent, la seconde est interrompue de 0,07 unité de part et d'autre de la première et une semelle de cœur les porte. Les traverses sont communes (perpendiculaires à l'axe d'entrée, ou à la voie extérieure pour l'aiguillage courbe) tant que les voies se touchent, puis propres à chaque route, avec des demi-traverses aux ports. Tringle, boîtier et levier sont ceux de l'aiguillage simple ; le levier du triple prend trois angles.
- **Poids** (consigne du propriétaire du 4 décembre 2026) : les arcs N6 sont échantillonnés tous les 3,75° (`ARC_STEP`), plus grossièrement que les courbes ordinaires (`generate.py`, 1,25°) et sans la densité qu'avaient alors les aiguillages courbes N5 (allégés depuis, voir ci-dessus) ; `network_kit.py` affiche les triangles et les Ko de chaque GLB écrit. Toutes les poses N6 restent sous 400 Ko sauf le virage compact N6.4 (457 Ko, quatre voies, soit environ quatre courbes ordinaires). Chaque pose reste un GLB complet (le chargeur n'assemble pas de socle fixe et de lames séparés ; le changer dépasse N6). Outils utilisés : Python 3.13, trimesh 4.11.1, numpy 2.3.5, shapely 2.1.2.
- **Allègement des modèles N5** (4 décembre 2026, aiguillages simples R32 à R120 et variantes N5.2 à N5.5) : les poses sont construites avec la finesse `LIGHT` de `generate.py` (gestionnaire `detail`) au lieu de la finesse d'origine `Detail()`. Rails : sections placées sur les seuls virages, une tous les 2,5° au plus (`turn_stations`, aucune sur les alignements ; écart de corde au plus 0,0037 unité sur R120). Lames : une section par 0,1 unité au lieu de 0,07. Patins : simples pavés de 12 triangles au lieu de pavés chanfreinés de 60. Contours extrudés (cœurs, semelles, traverses découpées) : sommets presque alignés retirés à 0,0005 unité (`outline`), aucun sommet déplacé. Export (`export_light` de `animate_turnout.py`) : traverses et patins ombrés à plat avec sommets partagés par face plane et identiques entre les poses (`share_facets`, rendu inchangé, correspondance un à un exigée par `TurnoutAnimator`), indices 16 bits (`compact`, partagé avec `network_kit.py`), GLB animé réduit aux nœuds mobiles (le jeu ne le charge pas). Les générateurs affichent les triangles et les Ko de chaque GLB écrit. Poids des 85 GLB N5 (Mo de 1 048 576 octets) : 58,23 → 9,50 (simples 15,48 → 3,12 ; courbes 33,26 → 4,73 ; symétriques 2,57 → 0,47 ; triple 1,97 → 0,34 ; communications 4,94 → 0,84) ; `assets/models/` passe de 87,0 à 38,3 Mo. Ports, catalogue et traverses inchangés ; rails à moins de 0,004 unité et lames à moins de 0,002 unité des anciens maillages. Deux régénérations successives donnent des GLB identiques octet pour octet, et les 289 autres GLB de `assets/models/` (dont les six R40 d'origine) sont inchangés.
- **Simplifications** : pas de contre-rails ni de champignon de cœur taillé sur les variantes ; les files d'un cœur très rasant (aiguillages courbes) se rejoignent sur une longue semelle.
- **Sens gauche** : symétrie exacte du sens droit (`mirror` de `animate_turnout.py`).
- **Reproduction** : `python art/prototypes/p203/turnout_catalog.py --kinds wye,curved,three_way,crossover` puis `python art/prototypes/p203/turnout_kit.py assets/models --catalog assets/rail_catalog.json` ; `animate_turnout.py` ne produit plus que les aiguillages simples (sans `geometry.kind`) et `turnout_kit.py` ignore les pièces en réseau N6 (`kind` = `network`).

## Pièces de voie complexes N6 (4 décembre 2026)

Les types de pièces viennent de la gamme TrixBrix (traversées-jonctions, communications, faisceau, embranchements, croisements, entraxe réduit, dételeur) ; leur géométrie suit uniquement la grille et les rayons du kit TinyTracks et leur aspect est celui du kit (traverses, patins, lames, boîtier), jamais celui d'un produit.

- **Description** (`network_catalog.py`) : chaque pièce est un `geometry.kind` = `network` dont chaque route est une suite de tronçons du kit (`["line", longueur]`, `["arc", rayon, pas de 11,25°, ±1]`) partant d'un port ; `geometry.paths` donne ces tronçons dans l'ordre des routes et sert de définition unique au validateur (`network_layout` de `tools/validate_rail_catalog.py`), au lecteur C++ (`networkLayout`) et au générateur. Ports, routes, états et levier sont écrits explicitement ; chaque route doit aboutir exactement (1e-8) sur son port. Les états suivent l'ordre du tour du levier `straight`, `diverging`, `diverging_right`, `diverging_far` ; le quatrième état et son modèle `diverging_far_model` sont propres à N6.
- **Construction** (`network_kit.py`) : générateur générique. Il échantillonne les routes (arcs tous les 3,75°), regroupe les files de rail confondues, détecte les lames (une file qui pénètre dans l'écartement d'une voie voisine ; pointe et talon là où l'écart passe sous 0,10, longueur bornée à 0,8–3,0), coupe les files qui se croisent (0,07 de part et d'autre, semelle de cœur), pose des traverses communes aux voies presque parallèles qui se touchent, puis propres à chaque voie, et place tringles et boîtier. Pour rester léger : patins en simples boîtes, sommets partagés par face pour les traverses, patins et le boîtier (ombrage plat), indices 16 bits ; le GLB animé ne contient que les nœuds mobiles.
- **Simplifications** : pas de contre-rails ni de cœur mobile ; un seul levier par pièce (les combinaisons de plusieurs leviers réels deviennent des positions successives).
- **Reproduction** : `python art/prototypes/p203/network_catalog.py --groups <groupes>` puis `python art/prototypes/p203/network_kit.py assets/models --piece <identifiant> ...` ; les GLB existants (N5 et antérieurs) ne sont pas régénérés.

| Ressource | Valeur |
|---|---|
| Identifiants (N6.1) | `rail.slip_double_r40_left` / `_right` (traversées-jonctions doubles, TJD) ; `rail.slip_single_r40_left` / `_right` (traversées-jonctions simples, TJS) |
| Fichiers (N6.1) | `assets/models/slip_<type>_r40_<sens>.glb`, `_diverging.glb`, `_animated.glb` (12 GLB, 1 325 580 octets) |
| Identifiants (N6.2) | `rail.crossover_double_r40` (communication double, en X) ; `rail.crossover_giant_r40_left` / `_right` (communication géante sur trois voies) |
| Fichiers (N6.2) | `assets/models/<stem>.glb`, `_diverging.glb`, `_diverging_right.glb`, `_diverging_far.glb`, `_animated.glb` (15 GLB, 3 426 644 octets) |
| Identifiants (N6.3) | `rail.yard_r40_left` / `_right` (faisceaux) ; `rail.yard_turnout_r40_left` / `_right` (aiguillages de faisceau, du sens du faisceau qu'ils prolongent) |
| Fichiers (N6.3) | faisceaux : `<stem>.glb`, `_diverging.glb`, `_diverging_right.glb`, `_animated.glb` ; aiguillages de faisceau : `<stem>.glb`, `_diverging.glb`, `_animated.glb` (14 GLB, 1 692 056 octets) |
| Identifiants (N6.4) | `rail.compact_curve_r40_r88_left` / `_right` (virages compacts) |
| Fichiers (N6.4) | `<stem>.glb`, `_diverging.glb`, `_diverging_right.glb`, `_diverging_far.glb`, `_animated.glb` (10 GLB, 3 919 484 octets) |
| Identifiants (N6.5) | `rail.tee_r40_r56_left` (R40 à gauche, R56 à droite) / `_right` (l'inverse) ; `rail.double_wye_r40_r56` |
| Fichiers (N6.5) | T : `<stem>.glb`, `_diverging.glb`, `_animated.glb` ; double Y : quatre poses et `_animated.glb` (11 GLB, 1 525 160 octets) |
| Origine | modèles originaux TinyTracks produits par `network_kit.py` ; aucune géométrie externe |
| Paramètres (N6.1) | deux droits de 6 unités qui se croisent en leur milieu à 22,5° (2 pas) ; jonction : droit de 3 − 5 tan 11,25° ≈ 2,0054, arc R40 de 22,5°, droit identique ; la TJD a deux jonctions (une par voie), la TJS une seule ; levier à deux positions (voies directes, jonctions) à 0,49 de l'axe d'entrée, du côté opposé à la voie croisée, 0,46 après l'entrée. Le sens (`left`, `right`) est celui de la voie croisée vue depuis l'entrée |
| Paramètres (N6.2) | voies parallèles de 8 unités à 2 unités d'entraxe ; diagonale : approche 0,5912, arc R40 de 22,5°, droit de 2 × 3,2370, arc inverse, approche (la diagonale de la communication N5) ; double : deux diagonales en X qui se croisent au milieu ; géante : trois voies (x = 0, ±2, ±4), une diagonale de la première à la deuxième et une de la deuxième à la troisième ; levier à quatre positions `straight` (voies directes), `diverging` (première diagonale), `diverging_right` (seconde), `diverging_far` (les deux) |
| Paramètres (N6.3) | faisceau : voie directe de 10 unités ; approche 0,3 et arc R40 de 22,5° communs, puis première voie (droit de 3,2370, arc inverse, droit jusqu'à z = -10, x = ±2) ou diagonale de 8,4627 jusqu'à x = ±3,6194 ; une courbe R40 inverse au bout de la diagonale ouvre la voie x = ±4. Aiguillage de faisceau : voie directe de 2 / sin 22,5° ≈ 5,2263 dans l'axe de la diagonale (décalage de 2 unités), branche qui tourne de 22,5° en sens inverse dès l'entrée puis 2 unités : posé au bout de la diagonale, il ouvre x = ±4 et la courbe finale x = ±6. Levier du faisceau à trois positions `straight`, `diverging` (première voie), `diverging_right` (diagonale) |
| Paramètres (N6.4) | trois aiguillages sur la voie d'entrée, tous les 4 unités (z = 0, -4, -8), détachent chacun un quart de cercle : R88 (rayon 11), R72 (9 après 4 unités de droit), R56 (7 après 8) ; la voie qui continue tourne en R40 (5 après 12). Un droit final (0, 2, 4, 6) amène les quatre sorties sur x = ±11, cap ±90°, à 2 unités d'entraxe (z = -11, -13, -15, -17). Levier à quatre positions : `straight` (R40), `diverging` (R88), `diverging_right` (R72), `diverging_far` (R56) |
| Paramètres (N6.5) | T : approche 0,3 puis deux quarts de cercle (8 pas) de rayons différents, R40 (5) d'un côté et R56 (7) de l'autre ; sorties à ±90°. Double Y : Y extérieur R56 de 22,5° par côté (approche 0,3), Y intérieur R40 de 11,25° par côté qui se sépare 2 unités plus loin, entre les branches extérieures ; droits finaux jusqu'à z = -8 (sorties à x = ±1,0955 et ±2,6127). Leviers : T à deux positions (gauche `straight`, droite `diverging`), double Y à quatre (intérieure gauche, intérieure droite, extérieure gauche, extérieure droite) |
| Paramètres (N6.6) | croisements sans levier ni lames (routes `always`, levier absent) : voie directe et voie croisée de même longueur qui se coupent en leur milieu ; 45° (4 pas) et 90° long sur 4 unités, 22,5° (2 pas) sur 6 unités pour que les voies s'écartent avant les ports ; étoile : quatre voies de 4 unités à 0°, 45°, 90° et 135° (routes `main`, `diagonal`, `cross`, `anti_diagonal`) |
| Paramètres (N6.7) | courbe sur droite : voie droite de 4 (R40) ou 6 unités (R56), coupée en son milieu, à angle droit, par le milieu d'un arc du même rayon sur 45° (4 pas, caps 6 à 10) ; deux arcs : arc principal sur 45° depuis l'entrée (caps 0 à 4), coupé en son milieu, à angle droit, par le milieu d'un second arc du même rayon (caps 8 à 12). Routes permanentes `main` et `cross` |
| Paramètres (N6.8) | entraxe réduit `CLOSE_SPACING` = 1,25 unité (10 studs : traverses écartées de 0,25, caisses de 0,9 espacées de 0,35) au lieu de 2 ; pièces de 6 unités. Branche : approche 0,3, arc R40 de 22,5°, droite de (1,25 − 2 × 5 (1 − cos 22,5°)) / sin 22,5° ≈ 1,2773, arc inverse, droite finale ≈ 0,6931 ; sortie parallèle à x = ±1,25. Triple : les deux branches. Communication : diagonale de la communication N5 recalculée pour 1,25 (approche ≈ 0,4966, droite centrale 2 × 0,6386). Leviers à deux positions (trois pour le triple) |
| Triangles (N6.1) | par pose : 4 568 / 4 540 (TJD), 3 360 (TJS) |
| Triangles (N6.2) | par pose : 7 656 (double), 7 564 (géantes) |
| Triangles (N6.3) | par pose : 5 240 (faisceaux), 2 044 (aiguillages de faisceau) |
| Triangles (N6.4) | par pose : 13 820 / 13 824 |
| Triangles (N6.5) | par pose : 4 940 / 4 912 (T), 5 644 (double Y) |
| Triangles (N6.8) | par pose : 2 204 (simples), 3 868 (triple), 3 756 (communications) |
| Triangles (N6.7) | 2 344 / 2 100 (courbe sur droite R40 / R56), 2 952 / 2 664 (deux arcs R40 / R56) |
| Triangles (N6.6) | 1 672 (45°), 2 116 (22,5°), 1 844 (90° long), 5 092 (étoile, 24 cœurs) |
| Licence | modèles 3D originaux : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; les scripts générateurs relèvent de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Lames intérieures** (N6.3) : une file qui quitte une voie tout en restant confondue avec une autre (voie de faisceau et diagonale communes au départ) porte aussi une lame, commandée par les deux voies ; les pièces N6.1 et N6.2 régénérées avec cette règle restent identiques octet pour octet. Une traverse coupée trop découpée pour être extrudée proprement est d'abord nettoyée (contour sans trous, sommets confondus retirés).
- **Adaptation (N6.8)** : l'entraxe « personnalisé » est fixé à une seule valeur, 1,25 unité, la plus petite qui garde 0,25 entre les traverses et un écart de caisses au-delà du seuil de détection des chevauchements ; les branches se prolongent par des droits parallèles (pas de courbe concentrique à 1,25, qui demanderait des rayons hors du kit).
- **Adaptation (N6.7)** : seules les géométries dont les quatre ports tombent sur le pas de 11,25° sont retenues : arcs de 45° coupés en leur milieu à angle droit, pour les rayons R40 et R56 (les plus serrés, ceux des gares) ; chaque pièce est sa propre symétrique, il n'y a donc pas de sens gauche/droit. Les rayons R72 à R120 se construiraient de la même façon mais ne sont pas livrés (gabarit plus large que l'intérêt en gare).
- **Adaptation (N6.6)** : les croisements à 45° et 22,5° « gauche » et « droit » sont identiques à une rotation près (la voie croisée part d'un côté ou de l'autre selon le sens de pose) ; une seule pièce par angle est livrée. Le 90° long porte l'identifiant `rail.crossing_long_90` pour qu'aucun identifiant ne soit le préfixe d'un autre (`rail.crossing_90`).
- **Adaptation (N6.5)** : les deux Y du double Y partant du même point se croiseraient (le R40 tourne plus vite au départ, le Y R56 plus ouvert le rattrape) ; le Y intérieur est donc reculé de 2 unités pour rester entre les branches extérieures (les files intérieures se croisent sur des cœurs).
- **Adaptation (N6.4)** : les voies ne sont pas concentriques pendant le virage (centres différents, sans croisement), mais leurs sorties sont parallèles à 2 unités d'entraxe ; elles se prolongent par des droits ou par des courbes de rayon libre. Pièce la plus lourde de N6 (environ 0,47 Mo par pose).
- **Adaptation (N6.3)** : le faisceau à 3 ou 4 voies est obtenu par assemblage (faisceau, puis aiguillage de faisceau éventuel, puis courbe R40) plutôt qu'en une seule grande pièce : les sorties des voies ne sont pas alignées sur le même z (2 unités d'entraxe imposent des diagonales de 22,5° décalées), à prolonger par des droits. L'« aiguillage perpendiculaire de faisceau » est ici posé dans l'axe de la diagonale à 22,5°, l'angle du kit, et non à angle droit.
- **Adaptation (N6.2)** : les leviers indépendants de chaque aiguillage deviennent les quatre positions d'un levier unique (toutes les combinaisons des deux communications) ; la communication géante à quatre voies est écartée : trois communications indépendantes demanderaient huit combinaisons, au-delà des quatre positions du levier. Le GLB animé ne décrit que le passage `straight` → `diverging` (le jeu ne le charge pas).
- **Adaptation à la grille (N6.1)** : les traversées-jonctions TrixBrix croisent à un angle propre à leur rayon ; ici l'angle est ramené à 22,5°, l'angle d'une courbe R40 du kit, pour que les quatre ports tombent sur le pas de cap de 11,25° et qu'une courbe R40 prolonge chaque voie.

## Reproduction

Depuis la racine du dépôt, avec les versions épinglées de `tools/requirements-linux-assets.txt` :

```sh
python art/prototypes/p203/generate.py assets/models --catalog assets/rail_catalog.json --no-render
python art/prototypes/p203/animate_turnout.py assets/models --catalog assets/rail_catalog.json
```

Pour la rampe, `generate.py` vérifie en plus la hauteur exacte des rails aux deux ports, la pente mesurée (10 %) et l'absence de débord au-delà des plans des ports. Régénération du 2 décembre 2026 après l'entrée de `rail.ramp` au catalogue : les dix GLB produits sont identiques octet pour octet à ceux du dépôt, `ramp.glb` compris.

Les GLB exportent leurs normales : traverses et patins (matières `tie` et `chair`) ont des sommets propres à chaque face, donc un ombrage plat à arêtes vives ; rails et lames gardent des normales lissées le long des courbes.

`generate.py` produit droit, rampe, courbe et croisement ; `animate_turnout.py` produit tous les aiguillages du catalogue (ou un seul avec `--piece rail.turnout_r40_left`). Les deux scripts vérifient l'étanchéité des maillages et la conformité des ports au catalogue. Sans `--no-render`, `generate.py` produit aussi des aperçus VTK.

## Historique

Les sections suivantes décrivent les références V4 (R40 de rayon 2,5 à 45°, R104), remplacées par le kit P4.A ; elles sont conservées pour la traçabilité.

## Recette Raylib

Avec les dépendances natives disponibles, ajouter au preset Release du jeu les options suivantes (utiliser le chemin absolu du dossier généré si nécessaire) :

```sh
cmake --preset native-release -DTINYTRACKS_BUILD_APP=ON -DTINYTRACKS_BUILD_TESTS=ON -DTINYTRACKS_TURNOUT_REFERENCE_DIR=build/r104-reference
cmake --build --preset native-release
ctest --preset native-release -R tinytracks_turnout_probe --output-on-failure
```

Sous Linux sans écran, préfixer CTest par `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a`. Les neuf captures sont enregistrées dans fixtures/r104-animation du dossier de build. La recette vérifie quatre maillages mobiles, l'évolution visible et le retour aux poses identiques. Pour la démonstration interactive native, passer les deux GLB statiques et `--interactive` à tinytracks_turnout_probe ; espace pour basculer. Ce mode n'est pas encore testé manuellement.

La recette Raylib interpole les sommets et normales des deux poses ; elle n'utilise pas directement les clips GLB, que le chargeur applicatif actuel ne supporte pas. Aucun système ferroviaire, occupation, sécurité, son ou contrôle tactile n'est implémenté par cette sonde. Ces exigences relèvent des tâches P2.05/P3.06/P3.07.

Recette du 1er décembre 2026 : GCC 14.2, Raylib 6.0 précompilé, Mesa logiciel sous Xvfb, CTest 13/13 (avec option des prototypes P0.08 également active), contrôleur documentaire 41 sources et 0 violation dans la copie de recette de phases 1/2 sans les deux sondes P0. Les deux poses statiques ont été importées par le chargeur concret avec 9 816 triangles chacune. Indices GLB uint32 convertis par Raylib en uint16 ; le budget des maillages est inférieur à 65 536 sommets par mesh. Les vérifications géométriques ne constituent pas encore une recette de circulation des trains.

## Correction V4 des traverses

Les trois scripts utilisent les mêmes paramètres de traverses : largeur 0,60, épaisseur longitudinale 0,125, espacement cible 0,28, marge d'extrémité 0,075. Jauge et hauteur des rails inchangées. Les traverses communes sont coudées localement : une portion horizontale côté direct et une portion radiale côté dévié. La séparation des rangées intervient dès que les rails laissent suffisamment de place aux attaches ; les extrémités peuvent être raccourcies. La génération vérifie l'absence de chevauchement, l'appui des rails, l'horizontalité de la portion droite, les espacements et la traverse terminale. Le R40 utilise un rayon de 2,5 et un angle de 45° ; les ports du R104 sont inchangés.

Recette V4 : 7 600 triangles par pose R40, 8 032 par pose R104 ; quatre maillages mobiles, deux clips de 250 ms. Les deux sondes Raylib indépendantes passent. CTest avec R104 V4 : 13/13. Pour la recette complémentaire R40, lancer directement tinytracks_turnout_probe avec les deux poses statiques R40 et un dossier de captures. Les vues de dessus et obliques ont été inspectées et comparées à la référence du propriétaire. La largeur de 0,60 reste provisoire jusqu'à l'extension P2.02 ; passage des roues, intégration au jeu et variantes gauche restent à valider. Les exports binaires restent séparés du dépôt ; les sources permettent de les reconstruire.

## Source unique des paramètres (P2.03a en cours)

Le JSON définit les ports, dimensions, traverses, états et chemins de sortie. Les scripts lisent ce fichier par défaut ; l'option `--catalog /chemin/catalogue.json` permet une recette sur une copie. Le générateur des droits/courbes parcourt les définitions de famille correspondante et écrit les GLB selon leur champ `model`. Celui des aiguillages sélectionne `rail.turnout_r40_right` ou `rail.turnout_r104_right` via `--radius`, lit les cotes des lames/cœur, vérifie les ports puis produit les deux poses et l'animation. Les cotes artistiques de section du rail et certaines dimensions du mécanisme restent propres au générateur, non couvertes par le JSON. Les chemins de vignettes dans le catalogue sont des destinations prévues, pas encore tous des fichiers disponibles. Le moteur C++ ne lit pas encore le catalogue et les modèles gauches restent à produire.
