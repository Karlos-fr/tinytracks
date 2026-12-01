# TinyTracks

A cozy cross-platform 3D railway sandbox. Build your own miniature tracks, control toy trains, decorate your world and enjoy dynamic weather, day-night cycles and warm lighting. Built with modern C++.

TinyTracks est en cours de développement. Les fonctionnalités décrites constituent des objectifs du projet, pas une liste de fonctionnalités déjà disponibles. Le socle cible Windows, Linux, Android et WebAssembly, avec une logique C++23 commune et un rendu Raylib. La phase 0 contient des sondes indépendantes du jeu ; le jeu lui-même n'est pas encore implémenté.

## Démarrage local (Windows / Linux)

Prérequis : Git, CMake 3.20 ou ultérieur, Ninja, Python 3.10 ou ultérieur et un compilateur C++23 compatible (MSVC depuis un terminal développeur Visual Studio sous Windows, GCC ou Clang sous Linux). Les sondes Raylib nécessitent en plus la bibliothèque 6.0 installée selon les instructions du plan.

Depuis la racine du dépôt, après installation des outils :

```sh
python -m pip install -r tools/requirements-dev.txt
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug
```

Remplacer `native-debug` par `native-release` pour le profil Release. Les sorties sont isolées dans `build/native-debug` et `build/native-release`. Les presets natifs compilent le cœur C++23 et les tests Catch2 sans Raylib ni GPU. Le premier téléchargement FetchContent nécessite un accès à GitHub. Les contrôles documentaires restent obligatoires. Les sondes de la phase 0 restent accessibles selon leur configuration CMake et les commandes consignées dans le plan. Le lanceur de compilation local est disponible pour les quatre cibles ; leur recette intégrale reste ouverte.

## Socle applicatif (P1.02, recette complète en attente)

Le build applicatif est distinct des sondes P0. Raylib n'est téléchargé que si le socle graphique est explicitement activé.

```sh
cmake -S . -B build/app-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DTINYTRACKS_BUILD_APP=ON -DTINYTRACKS_BUILD_TESTS=ON
cmake --build build/app-debug
ctest --test-dir build/app-debug --output-on-failure
```

Le point d'entrée normal lance une scène interactive provisoire (primitives 3D, caméra et menu bilingue). `tinytracks --verify` exécute seulement la sonde de liaison sans fenêtre. La compilation et le rendu réels du socle applicatif restent à recetter. Voir [le guide de compilation](docs/BUILD.md). Les options de la phase 0 restent désactivées dans ce dossier. Les builds de sondes et du jeu doivent utiliser des dossiers distincts (notamment pour éviter la macro Android de destruction forcée du contexte).

Dépendances FetchContent épinglées : Raylib 6.0 (zlib/libpng), nlohmann/json 3.12.0 (MIT), Catch2 3.8.1 (Boost Software License 1.0, tests uniquement). Les sources et notices originales de chaque dépendance restent soumises à leurs licences respectives ; conserver les notices lors d'une distribution. Le correctif ES3 de P0.07 est appliqué automatiquement au checkout Raylib Android téléchargé. En cas d'override local, le checkout doit correspondre au commit épinglé et être déjà corrigé pour Android.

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
