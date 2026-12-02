# Kit de rails TinyTracks — générateurs

Modèles originaux dont la **géométrie** suit le système de rails de jouet LEGO/TrixBrix (rayons, angles, longueurs) ; aucun fichier, nom ni visuel de ces marques n'est repris. Les paramètres sont lus depuis `assets/rail_catalog.json`, vérifié par `tools/validate_rail_catalog.py`. Les GLB produits sont versionnés dans `assets/models/` ; ces scripts ne sont relancés que lorsqu'un modèle ou le catalogue change.

## Kit P4.A (2 décembre 2026)

Échelle : 1 unité = 8 studs. Rayon « R40 » = 40 studs à l'axe de la voie, soit 5 unités.

| Pièce | Géométrie | Fichiers |
|---|---|---|
| `rail.straight` | 2 unités (16 studs) | `straight.glb` |
| `rail.curve_r40` | rayon 5, 22,5° (16 courbes par cercle) | `curve_r40.glb` |
| `rail.turnout_r40_left` / `_right` | voie directe 4 unités (32 studs) ; branche : approche 0,3, arc R40 de 22,5°, alignement final ; sortie déviée à ±1,1206 unité | `turnout_r40_<sens>.glb`, `_diverging.glb`, `_animated.glb` |
| `rail.crossing_90` | deux voies de 2 unités se coupant en leur milieu | `crossing_90.glb` |

- **Demi-traverses** : les traverses sont réparties régulièrement (pas cible 0,5 unité, soit 4 studs) et celles des extrémités sont coupées au raccord ; deux pièces raccordées forment une seule traverse. Le droit compte ainsi 4 intervalles, comme le droit LEGO.
- **Traverses des aiguillages** : sous la partie commune, le pas suit la branche déviée ; sur la voie directe, les traverses suivantes sont réparties régulièrement jusqu'au raccord (pas de 0,40 unité en fin de pièce au lieu de 0,30 auparavant).
- **Aiguillage gauche** : symétrie exacte de l'aiguillage droit par rapport à la voie directe (maillages, ports, animation).
- **Évitement** : un aiguillage suivi d'une courbe R40 inverse ramène une voie parallèle à 1,5012 unité (12 studs) de la voie directe.
- **Croisement** : voie principale continue, rails de la voie croisée interrompus au droit des rails principaux (vide de 0,14 unité : tête du rail et deux ornières de 3 mm), centre vide comme sur les croisements TrixBrix : les traverses voisines du centre forment un cadre en « # », celles de la voie croisée étant raccourcies pour s'arrêter contre les traverses principales.
- **Section de voie (P4.A2)** : écartement de 40 mm entre axes des rails, soit 5 studs et 0,625 unité ; traverses de 64 mm (8 studs, 1 unité), épaisses de 16 mm le long de la voie (2 studs, 0,25 unité), espacées de 32 mm (4 studs) ; les demi-traverses d'extrémité font 8 mm. Sources : page « Track Geometry » et schéma des cotes de L-Gauge (l-gauge.org), fichiers LDraw officiels 53401 et 53400 (library.ldraw.org). Le profil du rail (tête de 0,036 unité, soit environ 2,3 mm) est conservé ; la longueur de 64 mm et l'épaisseur de 16 mm des traverses sont confirmées par les sous-pièces LDraw 53401s01 et 53401s02 (le « 6 studs wide » du nom LDraw désigne les six rangées de tenons). Les tenons des traverses ne sont pas modélisés.
- **Cœur des aiguillages** : avec cet écartement, le rail intérieur de la branche croise la voie directe dans l'alignement qui suit l'arc ; `frog_position` de `tools/validate_rail_catalog.py`, partagé par le générateur, traite les deux cas.

## Reproduction

Depuis la racine du dépôt, avec les versions épinglées de `tools/requirements-linux-assets.txt` :

```sh
python art/prototypes/p203/generate.py assets/models --catalog assets/rail_catalog.json --no-render
python art/prototypes/p203/animate_turnout.py assets/models --catalog assets/rail_catalog.json
```

Les GLB exportent leurs normales : traverses et patins (matières `tie` et `chair`) ont des sommets propres à chaque face, donc un ombrage plat à arêtes vives ; rails et lames gardent des normales lissées le long des courbes.

`generate.py` produit droit, courbe et croisement ; `animate_turnout.py` produit tous les aiguillages du catalogue (ou un seul avec `--piece rail.turnout_r40_left`). Les deux scripts vérifient l'étanchéité des maillages et la conformité des ports au catalogue. Sans `--no-render`, `generate.py` produit aussi des aperçus VTK.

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
