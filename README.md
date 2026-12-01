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

Remplacer `native-debug` par `native-release` pour le profil Release. Les sorties sont isolées dans `build/native-debug` et `build/native-release`. Le build courant exécute les contrôles documentaires obligatoires ; à ce stade il ne produit pas encore d'exécutable du jeu. Les sondes de la phase 0 restent accessibles selon leur configuration CMake et les commandes consignées dans le plan. Les presets Android et Web et leur recette automatisée seront traités en P1.04.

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
