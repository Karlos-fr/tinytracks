# P0.03 — Standard C++ et chaînes de compilation

TinyTracks adopte C++23 comme socle commun. La sonde de bibliothèque valide notamment `std::expected` pour représenter les échecs attendus. Les modes expérimentaux C++26 restent réservés aux sondes. MSVC ne compile ni le message calculé de `static_assert` ni l'indexation des packs, et cette dernière échoue aussi avec GCC 14.2.0.

| Cible | Version minimale prise en charge et version de référence pour reproduire P0.03 |
|---|---|
| Windows x64 | Visual Studio Build Tools 2022 17.14.36, MSVC 19.44.35228 (outils 14.44.35207), SDK Windows 10.0.26100.0 et `/std:c++23preview` |
| Linux x86_64 | GCC et libstdc++ 14.2.0, paquets Ubuntu 24.04 `14.2.0-4ubuntu2~24.04.1`, avec `-std=c++23` |
| Android ARM64 | NDK `30.0.16248370` (r30, Clang 21.0.0 et libc++ fournie), cible `aarch64-linux-android24` et `-std=c++23` |
| Web wasm32 | Emscripten SDK `7.0.0` (build `6afbd83493d647051772d491124187d4e9a0cda9`, libc++ fournie), `-std=c++23` et Node.js `24.19.0` pour la sonde |

Ces seuils sont les versions minimales prises en charge par le projet pour le socle P0.03. Une autre version doit repasser la recette avant d'être prise en charge. API 24 désigne le niveau cible de compilation Android. L'exécution a été vérifiée sous API 37 dans l'émulateur avec traduction ARM64. Les versions des outils de build du jeu et les validations propres à Raylib seront fixées dans leurs tâches respectives.

La [matrice du plan](../../PLAN_DE_REALISATION.md#phase-0--cadrage-et-preuves-techniques-bloquante) contient les résultats et les commandes de reproduction.
