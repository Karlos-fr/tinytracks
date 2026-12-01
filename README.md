# TinyTracks

A cozy cross-platform 3D railway sandbox. Build your own miniature tracks, control toy trains, decorate your world and enjoy dynamic weather, day-night cycles and warm lighting. Built with modern C++.

TinyTracks est en cours de développement. Les fonctionnalités décrites constituent des objectifs, pas une liste de fonctionnalités déjà disponibles. **Linux est désormais la cible de développement et de recette** ; Windows, Android et WebAssembly seront portés ensuite. Un exécutable interactif Linux existe déjà (caméra orthographique, menu FR/EN, diorama 3D de référence, cache GPU). L'éditeur de voies et la simulation des trains ne sont pas encore réalisés.

## Priorité du développement

Le prochain jalon est un jeu réellement jouable sous Linux : construire un circuit à la souris, poser une locomotive, la faire circuler et actionner un aiguillage. Plateau et catalogue de départ volontairement limités ; monde par zones, catalogue exhaustif et portages ne sont plus des prérequis. Voir le [plan simplifié](PLAN_DE_REALISATION.md) et les [preuves historiques](https://github.com/Karlos-fr/tinytracks/blob/35a414e2d7793a13e627855d305451f96ec03d52/PLAN_DE_REALISATION.md).

## Démarrage local Linux (prioritaire)

Prérequis : Git, CMake 3.20 ou ultérieur, Ninja, Python 3.10 ou ultérieur et un compilateur C++23 compatible (MSVC depuis un terminal développeur Visual Studio sous Windows, GCC ou Clang sous Linux). Les sondes Raylib nécessitent en plus la bibliothèque 6.0 installée selon les instructions du plan.

Depuis la racine du dépôt, après installation des outils :

```sh
python -m pip install -r tools/requirements-dev.txt
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug
```

Remplacer `native-debug` par `native-release` pour le profil Release. Les sorties sont isolées dans `build/native-debug` et `build/native-release`. Les presets natifs compilent le cœur C++23 et les tests Catch2 sans Raylib ni GPU. Le premier téléchargement FetchContent nécessite un accès à GitHub. Les contrôles documentaires restent obligatoires. Les sondes de la phase 0 et leurs commandes sont conservées dans le plan historique.

## Application Linux et modèles 3D

Le build applicatif est distinct des sondes P0. Raylib n'est téléchargé que si le socle graphique est explicitement activé.

```sh
cmake -S . -B build/app-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DTINYTRACKS_BUILD_APP=ON -DTINYTRACKS_BUILD_TESTS=ON
cmake --build build/app-debug
ctest --test-dir build/app-debug --output-on-failure
```

Le point d'entrée normal lance le plateau plat jouable de 128 × 128 unités avec caméra bornée, picking au sol, menu FR/EN et une chaîne de présentation des quatre références V4 du catalogue. `tinytracks --demo` ouvre séparément le diorama 3D de référence, avec son GLB lorsqu'il est disponible et sa scène de secours sinon. `tinytracks --verify` exécute seulement la sonde de liaison sans fenêtre. Le socle graphique a été compilé et recetté sous Linux avec Raylib 6.0 et Xvfb/Mesa. Voir [le guide de compilation](docs/BUILD.md). Pour une recette Linux avec génération automatique des GLB et tests, voir la commande complète ci-dessous. Les options de la phase 0 restent désactivées dans ce dossier. Les builds de sondes et du jeu doivent utiliser des dossiers distincts (notamment pour éviter la macro Android de destruction forcée du contexte).

Dépendances FetchContent épinglées : Raylib 6.0 (zlib/libpng), nlohmann/json 3.12.0 (MIT), Catch2 3.8.1 (Boost Software License 1.0, tests uniquement). Les sources et notices originales de chaque dépendance restent soumises à leurs licences respectives ; conserver les notices lors d'une distribution. Le correctif ES3 de P0.07 est appliqué automatiquement au checkout Raylib Android téléchargé. En cas d'override local, le checkout doit correspondre au commit épinglé et être déjà corrigé pour Android.

### Recette Linux complète (socle)

Installer les dépendances Python puis exécuter la recette locale (GCC/Clang, CMake, Ninja, Raylib 6.0, Xvfb nécessaires) :

```sh
python3 -m pip install -r tools/requirements-dev.txt
python3 -m pip install -r tools/requirements-linux-assets.txt
python3 -m pip install Pillow==12.3.0 python-xlib==0.33
python3 tools/recipe_linux.py
```

La compilation génère les deux GLB P0.08 et les huit GLB ferroviaires V4, puis les distribue avec le binaire sans téléchargement d'archive de modèles. Pour un clone Git neuf, utiliser `--clone-dir /tmp/tinytracks-clean`. Ajouter `--quality` pour activer le contrôle de formatage et l'analyse statique avec LLVM 20. Voir les [prérequis, commandes et résultats de recette](docs/BUILD.md#recette-de-phase-1-linux-depuis-une-source-propre-prioritaire).

## Organisation

- `src/` : code applicatif et métier, séparé du rendu et des services plateforme.
- `assets/` : ressources du jeu et catalogues de traduction.
- `art/` : générateurs et sources de production des modèles originaux.
- `platforms/` : projets et lanceurs spécifiques Android et Web.
- `cmake/` : modules et configurations de compilation partagés.
- `tests/` : sondes, tests unitaires, tests d'intégration et fixtures.
- `tools/` : contrôles locaux et outils de génération.
- `docs/` : documentation technique complémentaire.

## Développement et licence

Les règles impératives figurent dans [AGENTS.md](AGENTS.md). Les exigences, tâches, résultats et blocages figurent dans [PLAN_DE_REALISATION.md](PLAN_DE_REALISATION.md). Aucun GitHub Actions : les contrôles et les tests sont exécutés localement. Les répertoires réservés sont alimentés au fil des tâches ; aucun module vide n'est présenté comme fonctionnel.

Le code est accessible sous PolyForm Noncommercial 1.0.0, selon le périmètre défini dans [LICENSE](LICENSE). L'exploitation commerciale nécessite une autorisation séparée.
