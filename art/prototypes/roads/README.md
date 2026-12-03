# Routes — générateur (P8.A2)

| Ressource | Valeur |
|---|---|
| Identifiants | `road.straight`, `road.curve` (90°), `road.curve_r32` à `road.curve_r120`, `road.cross_lights`, `road.tee_stop`, `road.roundabout` (famille `road`) et `rail.level_crossing` (famille `level_crossing`) du catalogue `assets/rail_catalog.json` |
| Fichiers | `assets/models/road_straight.glb` (60 triangles), `road_curve.glb` (554), `road_curve_r32.glb` à `road_curve_r56.glb` (142 chacun), `road_curve_r72.glb` à `road_curve_r120.glb` (106 chacun), `road_cross_lights.glb` (904), `road_tee_stop.glb` (456), `road_roundabout.glb` (1 942), `level_crossing.glb` (3 416, voie comprise) ; matières `asphalt`, `marking`, `sidewalk`, `curb`, `grass`, `bush`, `trunk`, `pole`, `housing`, `sign_red`, `sign_white`, `panel`, et `tie`, `chair`, `rail` reprises du droit ferroviaire |
| Origine | modèles originaux TinyTracks produits par `generate.py` (trimesh, numpy, versions épinglées de `tools/requirements-linux-assets.txt`) ; aucune géométrie externe |
| Paramètres | constantes en tête de `generate.py` : chaussée de 4 unités (deux voies de 2), dessus à 0,06, marquage à +0,008, trottoirs à 0,14 ; droite de 4, virage de 90° de rayon 6 (axe), virages aux rayons et angles des courbes ferroviaires (`RAIL_CURVES` : R32, R40, R56 à 22,5° ; R72 à R120 à 11,25°), carrefour et T de 8, rond-point de 12 (anneau de rayon 5, îlot de 2), passage à niveau de 6 × 6 (trois droits ferroviaires, lisses de 2,1 à 0,75 de haut, poteaux à 1,4 de l'axe de la voie) ; feux : lampes à 2,07 / 1,92 / 1,77 |
| Licence | modèles 3D originaux : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; le script générateur relève de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Repère** : 1 unité = 64 mm, Y vers le haut, sol à Y = 0. Comme pour les rails, le port `entry` est à l'origine, tourné vers +Z, et la pièce part vers -Z. Circulation à droite.
- **Marquage** : lignes de rive pleines, axe en tirets de 1 unité tous les 2 unités (le rythme continue d'une pièce à l'autre), ligne d'arrêt et passage piéton à chaque bras du carrefour, ligne STOP sur la voie sortante de la branche du T, lignes « cédez le passage » en tirets aux entrées du rond-point.
- **Panneaux** : un feu tricolore par arrivée du carrefour (sur le trottoir d'angle à droite de la voie entrante), un panneau stop octogonal (lettres en bâtons) à la branche du T, un panneau « cédez le passage » par entrée du rond-point.
- **Passage à niveau** : la voie est celle de `assets/models/straight.glb`, répétée trois fois (même définition géométrique que les rails, ports `entry`/`exit` à l'écartement ferroviaire) ; la route la croise au milieu (ports `west`/`east`, réservés aux routes), avec des panneaux de caoutchouc au ras des rails. À droite de chaque arrivée routière : ligne d'arrêt, poteau avec croix de Saint-André, deux feux rouges et boîtier de demi-barrière. Les lisses (`barriers` : axe, direction baissée, longueur) et les feux (`warning_lights`) ne sont pas dans le GLB : le jeu baisse les lisses en 1,5 s et fait clignoter les feux par paires quand un élément du train est à moins de 9 unités du centre (`world/level_crossing`).
- **Lampes** : elles ne sont pas dans les GLB. `generate.py --catalog assets/rail_catalog.json` écrit dans le catalogue, pour chaque pièce, ses ports, sa géométrie, son empreinte et, pour le carrefour, les quatre têtes de feu (`traffic_lights` : axe 0 pour les arrivées `entry`/`exit`, 1 pour `west`/`east` ; centres des lampes rouge, orange, verte). Le jeu les dessine et les allume selon le cycle de `world/traffic_light` (vert 6 s, orange 3 s, rouge de dégagement 1 s, axe après axe).
- **Empreintes** : rectangles (ou secteur d'anneau pour le virage) retirés de 0,01 sur leurs bords, pour que deux pièces raccordées ne se chevauchent pas.
- **Contrôles du générateur** : pose au sol, budget de 6 000 triangles par pièce, modèle contenu dans son empreinte, lampes au-dessus de l'empreinte.

Reproduction, depuis la racine du dépôt :

```sh
python art/prototypes/roads/generate.py assets/models --catalog assets/rail_catalog.json
```
