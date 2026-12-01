# Compilation et recette locale

## Prérequis communs

Git, Python 3.10+, CMake 3.20+, Ninja et compilateur C++23. Installer les modules du contrôle documentaire depuis la racine :

```sh
python -m pip install -r tools/requirements-dev.txt
```

Le téléchargement initial FetchContent nécessite un accès aux dépôts GitHub de Raylib, nlohmann/json et Catch2. Les révisions sont épinglées dans cmake/targets.cmake. Aucun contrôle obligatoire ne doit être désactivé.

## Windows et Linux

Sous Windows, ouvrir un terminal développeur Visual Studio avec MSVC x64. Sous Linux, disposer de GCC ou Clang et des dépendances de développement X11/OpenGL requises par Raylib.

```sh
python tools/build_local.py windows
# Ou sur Linux :
python tools/build_local.py linux
```

Lancer build/recipe-windows-debug/tinytracks.exe sous Windows ou build/recipe-linux-debug/tinytracks sous Linux. La commande avec --verify est une sonde de liaison sans fenêtre. Ajouter --configuration Release pour le profil Release. Les builds natifs déclenchent CTest.

Pour les tests du cœur sans Raylib :
```sh
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug
```

## Android ARM64

Installer le JDK compatible avec AGP 9.4.1, Gradle 9.8.2, le SDK Android (compileSdk android-37.0), NDK 30.0.16248370 et CMake 4.1.2. Configurer le SDK local selon les instructions de phase 0, puis :

```sh
python tools/build_local.py android
```

Équivalent : gradle -p platforms/android -PgameBuild=true -PgraphicsProbe=false assembleDebug. Installer l'APK produit via adb install -r suivi du chemin de l'APK affiché par le lanceur, puis :

```sh
adb shell am start -n org.tinytracks.game/android.app.NativeActivity
```

Le correctif ES3 de P0.07 est appliqué au checkout téléchargé. Pour un checkout local fourni par -PraylibDir, respecter exactement le commit retenu et appliquer préalablement ce correctif. Ne pas mélanger les builds des sondes P0 avec celui du jeu.

## WebAssembly

Activer l'environnement Emscripten validé en phase 0 (7.0.0), puis :

```sh
python tools/build_local.py web
python -m http.server 8000 --directory build/recipe-web-debug
```

Ouvrir http://localhost:8000/tinytracks.html dans un navigateur WebGL2. Le fichier HTML ne doit pas être ouvert directement via file://. Vérifier la console du navigateur pour les erreurs de chargement WASM et de contexte graphique.

## Contrôles et dépannage

- Le lanceur accepte --dry-run pour afficher les commandes sans compiler. Les options --cmake-arg=... sont disponibles hors Android.
- Sur GCC/Clang natif, ajouter --cmake-arg=-DTINYTRACKS_SANITIZERS=ON pour ASan/UBSan. clang-format et clang-tidy peuvent être activés avec TINYTRACKS_FORMAT_CHECK et TINYTRACKS_CLANG_TIDY si les outils sont installés.
- python tools/verify_catalogs.py --self-test contrôle les catalogues. TINYTRACKS_LOCALE=fr-FR, en-US ou qps-ploc force la locale sur les lanceurs natifs. Vérifier le bouton de changement de langue dans le menu.
- Une erreur Tree-sitter indique un module Python absent : installer les exigences locales dans le Python utilisé par CMake. Une erreur FetchContent nécessite de vérifier le réseau et les révisions épinglées.
- La scène de phase 1 utilise des primitives 3D : tester le pan, le zoom, l'orbite, le recentrage et le picking hors du panneau. Vérifier souris et tactile, pause/reprise et restauration du contexte.

## État de recette

Les tests autonomes C++ et le module de vérification des traductions ont été exécutés. Le build complet et la scène Raylib n'ont pas été exécutés dans l'environnement de développement actuel. Le stockage Android/Web, le chargement des GLB artistiques et la restauration GPU réelle restent à compléter. Le plan de réalisation fait foi pour les tâches ouvertes.
