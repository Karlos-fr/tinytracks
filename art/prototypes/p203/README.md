# Références de rails TinyTracks — P2.03b

Prototypes originaux inspirés du principe des voies de modélisme, pas de copie d'un modèle commercial. La géométrie finale et le catalogue ne sont pas encore figés. Le R104 produit par generate.py est la première version historique ; utiliser animate_turnout.py pour la version corrigée.

## Reproduction des maillages et des aperçus

Depuis la racine du dépôt :

```sh
python -m pip install -r art/prototypes/p203/requirements.txt
python art/prototypes/p203/generate.py build/rail-references
python art/prototypes/p203/animate_turnout.py build/r104-reference
python art/prototypes/p203/preview.py build/r104-reference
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
