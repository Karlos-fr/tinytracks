# Références de rails TinyTracks — P2.03b

Prototypes originaux inspirés du principe des voies de modélisme, pas de copie d'un modèle commercial. La géométrie finale et le catalogue ne sont pas encore figés. Les paramètres des quatre références sont maintenant lus depuis assets/rail_catalog.json, vérifié par tools/validate_rail_catalog.py. generate.py ne produit désormais que les droits et courbes ; les aiguillages V4 sont générés par animate_turnout.py. La version historique est conservée dans Git.

## Reproduction des maillages et des aperçus

Depuis la racine du dépôt :

```sh
python -m pip install -r art/prototypes/p203/requirements.txt
python tools/validate_rail_catalog.py assets/rail_catalog.json
python tools/test_rail_catalog.py
python art/prototypes/p203/generate.py build/rail-references --no-render
# Supprimer --no-render pour produire également les PNG VTK
python art/prototypes/p203/animate_turnout.py build/r104-reference
python art/prototypes/p203/preview.py build/r104-reference
python art/prototypes/p203/animate_turnout.py build/r40-reference --radius 40
python art/prototypes/p203/preview.py build/r40-reference --radius 40
```

Le dernier script produit des aperçus VTK à partir des deux poses GLB et un GIF de leur interpolation géométrique. Les deux clips du GLB animé (diverge et straight) durent 250 ms ; les pauses du GIF permettent l'inspection des états. Les maillages mobiles ont la même topologie et leurs talons restent fixes. La rotation du levier est une approximation par morphing. Le cœur présente deux ornières de 0,018 unité ; ce choix reste à valider avec les roues et les boudins. Pas de promesse de compatibilité physique LEGO/Trixbrix.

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
