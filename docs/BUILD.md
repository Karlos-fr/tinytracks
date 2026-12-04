# Compilation et recette locale

**Priorité actuelle : Windows natif.** Chaque tâche est recettée sous Windows (MSVC). Les commandes Linux, Android et Web restent valables ; ces plateformes sont revérifiées ultérieurement, au choix du propriétaire.

## Modèles GLB versionnés

Les modèles 3D sont des fichiers du dépôt dans `assets/models/` (kit de rails R40 décrit dans `art/prototypes/p203/README.md`, dioramas Pastel/Twilight). Chaque build les distribue avec le reste de `assets/` : copie à côté de l'exécutable sous Windows et Linux, assets de l'APK sous Android, `--embed-file` sous le Web. Aucune dépendance Python de génération n'est nécessaire pour compiler.

Les générateurs de `art/prototypes/` (p008, p203) sont des outils d'atelier, à relancer uniquement lorsqu'un modèle ou le catalogue change, avec les versions épinglées de `tools/requirements-assets.txt` :

```sh
python art/prototypes/p203/generate.py assets/models --catalog assets/rail_catalog.json --no-render
python art/prototypes/p203/animate_turnout.py assets/models --catalog assets/rail_catalog.json
python art/prototypes/p008/prototype.py assets/models --glb-only
```

Windows est la plateforme de référence de la génération des modèles (décision du propriétaire du 4 décembre 2026). Sous Windows, ces dépendances sont donc requises pour configurer le build : installer une fois `python -m pip install -r tools/requirements-assets.txt` sur le Python de la machine. CTest régénère alors les modèles dans le dossier de build et `tinytracks_rail_models` / `tinytracks_p008_models` échouent si les fichiers versionnés ne correspondent plus octet pour octet à leurs sources. Sous Linux, les mêmes versions produisent des écarts au dernier chiffre des flottants et un autre ordre de sommets dans les triangles, sans effet visuel : ce contrôle y est désactivé par défaut (`-DTINYTRACKS_RAIL_ASSETS=ON` et `-DTINYTRACKS_P008_ASSETS=ON` le réactivent pour un diagnostic). Les plateformes autres que Windows utilisent les GLB versionnés sans les régénérer.

## Prérequis communs

Git, Python 3.10+, CMake 3.20+, Ninja et compilateur C++23. Installer les modules du contrôle documentaire depuis la racine :

```sh
python -m pip install -r tools/requirements-dev.txt
```

Le téléchargement initial FetchContent nécessite un accès aux dépôts GitHub de Raylib, nlohmann/json et Catch2. Les révisions sont épinglées dans cmake/targets.cmake. Aucun contrôle obligatoire ne doit être désactivé.

## Environnements des quatre plateformes (N7.0)

Vérifier les chaînes avant toute compilation ; le script ne télécharge rien et liste ce qui manque (code de retour non nul) :

```sh
python tools/check_toolchains.py --emsdk D:\emsdk          # linux, web et android
python tools/check_toolchains.py android                     # une seule plateforme
```

Versions retrouvées ou installées le 4 décembre 2026 sur la machine de développement (Windows 11) :

| Plateforme | Outils | Emplacement |
|---|---|---|
| Linux | Ubuntu 24.04 (chroot `debootstrap` depuis archive.ubuntu.com, noble + noble-updates + noble-security), GCC 14.2.0, Clang/clang-format/clang-tidy 20.1.2, CMake 3.28.3, Ninja 1.11.1, Xvfb, Node 18.19.1, Python 3.12.3 et venv `/opt/tinytracks-venv` (exigences épinglées de `tools/requirements-dev.txt` et `tools/requirements-assets.txt`, Pillow 12.3.0, python-xlib 0.33) | `/srv/noble` dans la distribution WSL2 `Ubuntu-22.04` (2,2 Go) |
| Web | emsdk 7.0.0 (Node 24.19.0 fourni), Chrome 158 local pour la recette | `D:\emsdk` |
| Android | JDK 25.0.2, Gradle 9.8.2 (wrapper), SDK `android-37.0`, build-tools 36.0.0, NDK 30.0.16248370, CMake 4.1.2, émulateur et image `android-37.0/google_apis_playstore/x86_64`, AVD `Medium_Phone_API_37.0` | `%LOCALAPPDATA%\Android\Sdk` |

Création du chroot Linux (une fois, en root dans la distribution WSL) :

```sh
apt-get install debootstrap
debootstrap --variant=minbase --components=main,universe noble /srv/noble \
    http://archive.ubuntu.com/ubuntu /usr/share/debootstrap/scripts/gutsy
sh tools/linux_chroot.sh apt-get install gcc-14 g++-14 clang-20 clang-format-20 clang-tidy-20 \
    libclang-rt-20-dev cmake ninja-build git python3-venv xvfb xauth nodejs \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
sh tools/linux_chroot.sh python3 -m venv /opt/tinytracks-venv
```

`tools/linux_chroot.sh` monte `/proc`, `/sys`, `/dev`, `/tmp` et les disques `/mnt/<lettre>` dans le chroot (Raylib localise ses assets par `/proc/self/exe`), puis exécute la commande avec le venv en tête du `PATH`. Depuis Windows : `wsl -d Ubuntu-22.04 -u root -- sh /mnt/d/VibeCoding/tinytracks/tools/linux_chroot.sh <commande>`.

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

**Ressources dans l'APK (N7.3, 4 décembre 2026) :** la fermeture au démarrage constatée en P3.C (« catalogue GLB ferroviaire indisponible », `GetApplicationDirectory()` valant `/`) est corrigée. La tâche Gradle `syncGameAssets` range `assets/` sous `assets/assets/` dans l'APK ; le renderer garde ses chemins « assets/... » et teste leur présence par `src/rendering/asset_files.*` (`AAssetManager`), les GLB sont lus par `LoadFileData` (redirigé par Raylib vers l'`AAssetManager`) et le cœur ajoute le préfixe dans `android_services.hpp`. Recette : émulateur API 37 et un appareil réel Android 13, voir le tableau N7 ci-dessous. Gradle 9.8.2 vient du wrapper et n'est pas dans le `PATH` : `tools/check_toolchains.py` donne son dossier.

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
- Circuit enregistré (P7.A) : Options > Général > Circuit. « Enregistrer » écrit `circuit.json` à côté de `settings.json` (Windows : `%LOCALAPPDATA%\TinyTracks`, Linux : `$XDG_DATA_HOME/TinyTracks` ou `~/.local/share/TinyTracks`, Web : IndexedDB, Android : stockage interne), par écriture atomique. « Charger », « Circuit vide » et « Démonstration » remplacent le circuit en cours et demandent un second clic dans les 4 secondes. Le fichier (format_version 1, documenté dans `src/persistence/circuit_file.hpp`) contient rails, hauteurs, ponts, positions des aiguillages et, depuis N3.7, toute la flotte à l'arrêt (champ `fleet` : trains, wagons garés, véhicules déraillés et train actif ; les anciens fichiers à un seul train, champ `train`, restent lus) ; un fichier invalide est refusé sans toucher à la partie en cours. Le jeu démarre toujours sur le circuit de démonstration.
- Sans variable, le jeu démarre sur la petite ville (P8.A4) : voie fermée qui franchit la rue principale sur un pont et la recroise à un passage à niveau, routes sans impasse avec rond-point, carrefour à feux, deux arcs et une rocade. Accélérer le train avec la flèche haut.
- TINYTRACKS_DEMO_CIRCUIT=crossings charge l'ancienne boucle de présentation (P6.B) : la boucle à trois croisements et, sur sa ligne sud, un aiguillage gauche qui ouvre une voie de garage en impasse hors de la boucle (80 pièces, une seule extrémité libre). Le train, une locomotive et son premier wagon porte-conteneur, est posé hors des aiguillages. Pour la recette : accélérer (flèche haut), cliquer le levier de l'aiguillage pour la voie de garage, le train y entre et s'arrête seul au bout ; reculer (flèche bas jusqu'à la marche arrière), il ressort wagon en tête ; remettre l'aiguillage pour reprendre la boucle.
- TINYTRACKS_DEMO_CIRCUIT=turnouts charge, au lieu de la boucle de présentation, l'ovale de recette des aiguillages (P6.A) : un aiguillage gauche et un droit, chacun avec une voie en impasse. Variable de développement, sans effet sur le circuit par défaut.
- TINYTRACKS_DEMO_CIRCUIT=storey charge l'ovale posé à un étage au-dessus d'une ligne au sol (P6.C) ; TINYTRACKS_DEMO_CIRCUIT=ramp charge la boucle de recette de la rampe (P6.D) : dix rampes montent d'un étage (40 plaques), quatre droits en hauteur enjambent une voie en impasse au sol, dix rampes retournées redescendent, puis demi-cercle, ligne sud au sol et demi-cercle. La locomotive part du pied de la montée (flèche haut pour accélérer). Chaque raccord en hauteur repose sur son support automatique (P6.E). Variables de développement, sans effet sur le circuit par défaut.
- TINYTRACKS_DEMO_CIRCUIT=bridge charge la recette du pont modulaire (P6.F) : la même boucle des rampes, dont les trois premiers droits en hauteur (X de -4 à 2, 40 plaques) forment un pont au-dessus d'une voie au sol en impasse passant en X = 0, sous un raccord interne où un support de viaduc la couperait ; une pile de 37 plaques à chaque bout, le dernier droit en hauteur reste en viaduc. Le style (bois et laiton ou briques grises à treillis traversant) suit le réglage « Ouvrages » du menu Options. Pour essayer la commande : sélectionner des rails en hauteur puis cliquer la tuile Pont / viaduc de la barre d'outils (une seconde fois pour revenir au viaduc). Variable de développement, sans effet sur le circuit par défaut.
- TINYTRACKS_DEMO_CIRCUIT=infinity charge le huit de recette du relief (P6.G), à la manière d'une boucle infinie : deux branches de 46 unités se croisent à angle droit au centre du plateau, la branche au sol en X = 0 et la branche haute en Z = 0. La branche au sol (23 droits) part du sud vers le nord ; la boucle nord-est (trois quarts de cercle de 4 courbes R40 séparés par deux côtés de 9 droits) la ramène sur la branche haute, qui monte d'un étage par 10 rampes (40 plaques, 10 %), franchit la voie au sol sur un pont de 3 droits (6 unités, une pile de 37 plaques à chaque bout, en X = -3 et X = 3), redescend par 10 rampes vers l'ouest, puis la boucle sud-ouest referme le huit. 106 pièces (62 droits, 20 rampes, 24 courbes), aucune extrémité libre ; X et Z de -28 à 28, le huit s'étendant selon la diagonale que la caméra initiale montre à l'horizontale (dézoomer pour le voir en entier). La locomotive part du premier droit au sol (accélérer pour la lancer) et tourne sans fin, passant alternativement sous le pont et dessus. Sous un pont, la voie au sol exige 38 plaques de séparation (étage moins tablier) : l'étage de 40 plaques suffit ; les 45 plaques de kBridgeClearancePlates ne concernent qu'une voie posée au-dessus d'un rail ponté. Le style du pont et des supports suit le réglage « Ouvrages ». Sous Windows (PowerShell) : `$env:TINYTRACKS_DEMO_CIRCUIT='infinity'; .\build\p3c-windows-debug\tinytracks.exe`. Variable de développement, sans effet sur le circuit par défaut.
- TINYTRACKS_DEMO_CIRCUIT=r56 charge la recette de la courbe R56 (P6.H) : deux ovales concentriques de mêmes centres (X = ±6), l'ovale R40 au sol (lignes en Z = ±5) et, autour, l'ovale R56 à un étage (lignes en Z = ±7, 2 unités d'entraxe). Le demi-cercle est de l'ovale R56 (8 courbes) est un pont, avec une pile de 37 plaques à chaque bout ; le reste repose sur ses supports. 56 pièces (24 droits, 16 R40, 16 R56). La locomotive part de l'ovale R56. Sous Windows (PowerShell) : `$env:TINYTRACKS_DEMO_CIRCUIT='r56'; .\build\p3c-windows-debug\tinytracks.exe`. Variable de développement, sans effet sur le circuit par défaut.
- TINYTRACKS_DEMO_CIRCUIT=curves charge la recette des courbes TrixBrix (P6.J) : six ovales concentriques au sol, de la R120 (extérieur) à la R40 (intérieur), à 2 unités d'entraxe, et un cercle de seize R32 centré en X = 30. 248 pièces. La locomotive part de l'ovale R120 ; dézoomer pour tout voir. Sous Windows (PowerShell) : `$env:TINYTRACKS_DEMO_CIRCUIT='curves'; .\build\p3c-windows-debug\tinytracks.exe`. Variable de développement, sans effet sur le circuit par défaut.
- TINYTRACKS_DEMO_CIRCUIT=roads charge la recette des routes (P8.A2) : une boucle routière (rond-point, carrefour à feux tricolores, intersection en T avec stop, quatre virages et des droites) autour d'un ovale R40 qui porte la locomotive ; une route descend du carrefour et franchit l'ovale par deux passages à niveau ; quatre lampadaires (P8.B2) dans les coins. 46 pièces. Les feux alternent leurs deux axes sur un cycle de 20 s ; les barrières se baissent quand le train approche. Une dizaine de voitures y circulent (P8.A3) : arrêt au feu rouge, au stop, devant les barrières, cédez-le-passage au rond-point ; la tuile « Voitures » de la barre en ajoute ou en retire au clic.
- TINYTRACKS_LOCOMOTIVE=steam pose, au premier lancement sans train et avec la commande « Circuit de démonstration », la locomotive à vapeur (N2) suivie de son tender et du premier wagon, au lieu de la diesel : bielles animées, fumée au rythme des roues, jets des purgeurs au démarrage, lueur du foyer la nuit. Sous Windows (PowerShell) : `$env:TINYTRACKS_LOCOMOTIVE='steam'; .\build\p3c-windows-debug\tinytracks.exe`. Variable de développement et de recette : depuis N3.1, le joueur pose lui-même ses locomotives et wagons depuis le groupe « Matériel roulant » de la barre d'outils ; le circuit enregistré mémorise chaque véhicule et son type (champ `fleet` depuis N3.7 ; champ `locomotive` du train des anciens fichiers, `diesel` par défaut).
- TINYTRACKS_LOADING_STATS=1 journalise, à la fin du chargement puis du fondu, les intervalles entre images de l'écran de chargement (nombre, moyenne, centile 95, maximum après la première image, première image) : ligne `TinyTracks: images du chargement : ...`. Le chargement est découpé en tâches fines (un modèle, une pose ou un programme de shader par tâche) exécutées par tranches d'au plus 12 ms entre deux images à 60 Hz ; sur le bureau, les GLB sont lus et validés par un fil de travail (`GlbPrefetcher`) et le catalogue en arrière-plan ; sur le Web et Android tout reste sur le fil principal. Sous Windows (PowerShell) : `$env:TINYTRACKS_LOADING_STATS='1'; .\build\p3c-windows-release\tinytracks.exe`. Variable de diagnostic, sans effet sur le jeu.
- Une erreur Tree-sitter indique un module Python absent : installer les exigences locales dans le Python utilisé par CMake. Une erreur FetchContent nécessite de vérifier le réseau et les révisions épinglées.
- La scène de phase 1 utilise des primitives 3D : tester le pan, le zoom, l'orbite, le recentrage et le picking hors du panneau. Vérifier souris et tactile, pause/reprise et restauration du contexte.

## État de recette

### Matrice des quatre plateformes (P3.C, 2 décembre 2026)

| Plateforme | Chaîne | Commandes | Résultat |
|---|---|---|---|
| Windows | MSVC 2022 Build Tools (`vcvars64.bat`), Ninja | `cmake -S . -B build/p3c-windows-debug`, `cmake --build`, `ctest` puis lancement de `tinytracks.exe` depuis son dossier et depuis `C:\Windows` | 19/19 CTest, dont le cache GPU ; plateau, menu et rails affichés dans les deux cas |
| Linux | Chroot Ubuntu 24.04 sous WSL2, `CC=gcc-14 CXX=g++-14`, LLVM 20.1.2 | `tools/recipe_linux.py --quality --raylib-prebuilt … --json-source … --catch2-source …` | Voir la recette P3.C du plan |
| Android | Gradle 9.8.2, JDK 25, AGP 9.4.1, NDK 30.0.16248370, émulateur API 37 x86_64 (arm64 traduit) | `python tools/build_local.py android`, `adb install -r`, `adb shell am start -n org.tinytracks.game/android.app.NativeActivity` | APK construit avec les dix GLB ; fermeture au démarrage (limite connue ci-dessus) |
| Web | emsdk 7.0.0, Chrome 158 local | `python tools/build_local.py web`, `python -m http.server`, page `tinytracks.html` | Plateau, menu et rails affichés ; WebGL2 actif, aucune erreur console |

### Matrice des quatre plateformes (N7, 4 décembre 2026, à valider par le propriétaire)

Commandes réellement exécutées ; détails, captures et limites dans PLAN_NUIT.md (N7.1 à N7.4). Outils vérifiés par `python tools/check_toolchains.py --emsdk D:\emsdk`.

| Plateforme | Chaîne | Commandes | Résultat |
|---|---|---|---|
| Windows | MSVC 2022 Build Tools (`vcvars64.bat`), Ninja | `cmake -S . -B build\p3c-windows-debug`, `cmake --build build\p3c-windows-debug`, `ctest --test-dir build\p3c-windows-debug --timeout 450` | 42/42 hors `tinytracks_circuit_file_tests`, non compilé à cause d'un test N8.5 en cours d'écriture ; ville de référence capturée |
| Linux | WSL2 `Ubuntu-22.04`, chroot `/srv/noble` (Ubuntu 24.04) par `tools/linux_chroot.sh` ; GCC 14.2.0, Clang/clang-format/clang-tidy 20.1.2, CMake 3.28.3, Ninja 1.11.1, Xvfb, venv `/opt/tinytracks-venv` | `CC=gcc-14 CXX=g++-14 cmake -S . -B /root/n7/gcc -G Ninja -DCMAKE_BUILD_TYPE=Release -DTINYTRACKS_BUILD_APP=ON -DTINYTRACKS_BUILD_TESTS=ON -DTINYTRACKS_LINUX_UI_TEST=ON`, `cmake --build`, `ctest --output-on-failure --timeout 900 -j 4` ; mêmes options avec `clang-20`, Debug et `-DTINYTRACKS_SANITIZERS=ON` ; `xvfb-run -a -s '-screen 0 1280x800x24' python3 tools/capture_linux_scenes.py /root/n7/gcc/tinytracks build/n7/linux` | GCC 46/47 (échec `tinytracks_rail_models` : GLB générés sous Linux différents des GLB versionnés, identiques sous Windows) ; ASan + UBSan sans rapport, `linux_ui` 2/2 ; six scènes capturées ; clang-tidy en erreurs : 138 diagnostics dans du code antérieur à N7 |
| Android | Gradle 9.8.2 (wrapper, hors `PATH`), JDK 25.0.2, AGP 9.4.1, NDK 30.0.16248370, CMake 4.1.2, plateforme android-37.0, émulateur `Medium_Phone_API_37.0` (x86_64, arm64 traduit) | `gradle.bat -p platforms/android -PgameBuild=true -PgraphicsProbe=false assembleDebug --console=plain`, `adb install -r platforms\android\build\outputs\apk\debug\tinytracks-probe-debug.apk`, `adb shell am start -n org.tinytracks.game/android.app.NativeActivity`, `adb shell input …`, `adb exec-out screencap -p` | APK 28,5 Mo ; émulateur : lancement, toucher, Retour, reprise, ANR vers 9-10 min avec le disque C: plein, puis émulateur bloqué faute d'espace ; appareil réel Android 13 : plein écran, toucher, glisser, appui long, Retour, reprise, 5 min sans plantage, chargement 2,2 s |
| Web | emsdk 7.0.0, Chrome local piloté par Playwright (rendu SwiftShader) | `emcmake cmake -S . -B build\n7-web -G Ninja -DCMAKE_BUILD_TYPE=Release -DTINYTRACKS_BUILD_APP=ON -DTINYTRACKS_BUILD_TESTS=OFF`, `cmake --build build\n7-web`, `python tools/recipe_web.py build\n7-web build\n7\web --steps <actions.json>` | WebGL2 ; 42 647 091 octets ; prêt en 3,3 à 7,2 s ; aucune erreur console ; chargement animé, souris, molette, clavier, langue conservée (IndexedDB), nuit et neige |

Sous MSVC, Catch2 est compilé en C++23 comme les tests ; sinon sa détection de `std::string_view` diffère et `tinytracks_core_tests` échoue à la liaison. Le jeu Android est lié à `GLESv3`, exigé par Raylib en ES3. `tools/build_local.py` résout `gradle.bat` sous Windows.

Les tests autonomes C++ et le module de vérification des traductions ont été exécutés. Le build CMake Release et la scène Raylib ont été exécutés sous Linux avec le paquet officiel précompilé (voir recette ci-dessous). Les autres plateformes restent à recetter. Le stockage Android/Web, le chargement des GLB artistiques et la restauration GPU réelle restent à compléter. Le plan de réalisation fait foi pour les tâches ouvertes.


### Recette Linux avec Raylib précompilé (hors ligne)

Le mode de compilation par défaut conserve le commit source Raylib épinglé en P0.10. Pour une machine Linux x64 sans en-têtes de développement X11/OpenGL, une option de recette permet d'utiliser le [paquet officiel Raylib 6.0 Linux amd64](https://github.com/raysan5/raylib/releases/download/6.0/raylib-6.0_linux_amd64.tar.gz). SHA-256 de l'archive : `b64ba618a19e7da9e9c0e09bb398ecfd477a77d2d7231901bafc8739d27c08d2`. Le module CMake contrôle aussi les empreintes des trois fichiers effectivement utilisés. Ne pas utiliser cette option pour Android, Web, Windows ou en cross-compilation.

```sh
cmake --preset native-release -DTINYTRACKS_BUILD_APP=ON \
  -DTINYTRACKS_RAYLIB_PREBUILT_DIR=/chemin/raylib-6.0_linux_amd64 \
  -DFETCHCONTENT_SOURCE_DIR_TINYTRACKS_JSON=/chemin/json-3.12.0 \
  -DFETCHCONTENT_SOURCE_DIR_TINYTRACKS_CATCH2=/chemin/Catch2-3.8.1
cmake --build --preset native-release
ctest --preset native-release
TINYTRACKS_LOCALE=fr-FR ./build/native-release/tinytracks
```

Les deux overrides JSON et Catch2 ne sont nécessaires qu'en mode hors ligne. Conserver l'arborescence et les liens symboliques du paquet Raylib décompressé. Le contrôle Tree-sitter reste obligatoire. La compilation des sources de Raylib n'est pas couverte par ce mode. Le 1er décembre 2026 : build et CTest 7/7 réussis ; fenêtre et interactions souris vérifiées sous Xvfb/Mesa llvmpipe. Les tests Windows, Android et Web ainsi que le chargement des GLB artistiques restent ouverts.


## Recette graphique des ressources originales (P1.08)

Générer les deux prototypes avec le script existant et ses dépendances Python de production (hors runtime du jeu) :

```sh
python -m pip install -r art/prototypes/p008/requirements.txt
python art/prototypes/p008/prototype.py build/prototypes-p008
```

Si les deux GLB Pastel et Twilight ont déjà été générés, utiliser leur répertoire existant. Configurer le build natif avec l'application et les tests, en conservant les éventuels overrides locaux des dépendances documentés plus haut :

```sh
cmake --preset native-release -DTINYTRACKS_BUILD_APP=ON -DTINYTRACKS_BUILD_TESTS=ON -DTINYTRACKS_PROTOTYPE_DIR=build/prototypes-p008
cmake --build --preset native-release
ctest --preset native-release
```

Utiliser un chemin absolu pour TINYTRACKS_PROTOTYPE_DIR si la configuration est lancée depuis un autre répertoire. Sous Linux sans écran, exécuter `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset native-release`. La recette ouvre une fenêtre, charge les deux scènes, vérifie leurs maillages, matériaux et pixels, détruit puis recrée le contexte et contrôle la restauration. Les quatre captures sont écrites dans `build/native-release/fixtures/p008-render/`. Sans TINYTRACKS_PROTOTYPE_DIR, le test graphique est compilé mais n'est pas enregistré dans CTest.

Le chargeur est limité aux GLB statiques originaux sans textures ni animations. Le rendu utilise le shader par défaut ; seuls les facteurs émissifs sont restaurés, pas encore les effets d'éclairage. Recette Linux réussie (8/8 CTest) ; l'intégration dans la scène interactive et les autres plateformes reste à valider.


## Services de fichiers (P1.06)

Les assets du bureau sont copiés à côté de l'exécutable. Données utilisateur : `%LOCALAPPDATA%/TinyTracks` sous Windows, `$XDG_DATA_HOME/TinyTracks` ou `$HOME/.local/share/TinyTracks` sous Linux ; Android utilise le répertoire privé NativeActivity, Web utilise IDBFS. Les réponses de stockage sont consommées avec poll et le pont Web n'annonce le succès qu'après synchronisation. Le stockage de mondes et les réglages ne sont pas encore raccordés aux commandes joueur.

Les tests natifs incluent tinytracks_platform_tests et, si Node est installé, tinytracks_web_storage_protocol. Ce dernier simule le système de fichiers IDBFS ; il ne valide pas IndexedDB réel ni la compilation Emscripten. Recette Linux 10/10 ; Android et Web restent à tester.

## Recette automatisée de l'interface Linux (P1.07/P1.10)

Le script de recette est indépendant de la simulation et ne nécessite aucune modification du moteur. Il utilise un serveur X11 isolé (Xvfb), le rendu Mesa logiciel et des événements natifs XTest. Installer `xvfb` et `xauth` selon la distribution, puis les dépendances Python de test dans l'environnement de CMake :

```sh
python -m pip install Pillow python-xlib
cmake --preset native-release -DTINYTRACKS_BUILD_APP=ON -DTINYTRACKS_BUILD_TESTS=ON \
  -DTINYTRACKS_LINUX_UI_TEST=ON
cmake --build --preset native-release
ctest --preset native-release -R '^tinytracks_linux_ui$' --output-on-failure
```

En mode hors ligne, ajouter les overrides du paragraphe Raylib précompilé. Pour le lancement direct du même test :

```sh
xvfb-run -a python tools/test_linux_ui.py build/native-release/tinytracks build/native-release/fixtures/linux-ui
```

Le script produit onze PNG de la vraie fenêtre et un journal dans le dossier de recette. Ne pas le lancer sur une session X11 de travail : utiliser Xvfb. La recette vérifie le changement de langue sans fuite vers le monde, le zoom, l'orbite, le picking, Échap, R, le pan, la molette, le redimensionnement, l'utilisation du menu après celui-ci et la fermeture. Elle ne constitue pas un benchmark ni un test tactile. La vérification visuelle des accents est complémentaire. Ajouter `--demo` pour exécuter la même recette sur le diorama historique distinct du plateau jouable.

Résultat du 1er décembre 2026 : 14/14 CTest sur la copie du socle Linux, dont la nouvelle recette UI (script identique au blob Git). Le build complet depuis le HEAD actuel reste à effectuer ; les dernières modifications du catalogue ferroviaire ne sont pas incluses dans cette preuve.

## Décor GLB de référence dans le renderer (P1.08 Linux)

Le renderer charge désormais facultativement `assets/models/pastel.glb` après la création de la fenêtre. Pour produire ce modèle original, utiliser le générateur P0.08 :

```sh
python -m pip install -r art/prototypes/p008/requirements.txt
python art/prototypes/p008/prototype.py build/prototypes-p008
mkdir -p build/native-release/assets/models
cp build/prototypes-p008/pastel.glb build/native-release/assets/models/pastel.glb
cd build/native-release
./tinytracks
```

La commande de copie est destinée au build Linux ; elle ne remplace pas l'intégration permanente des assets au dépôt. L'application utilise les chemins relatifs à son répertoire de travail, comme le script de recette UI. Sans ce GLB, elle conserve la scène de primitives. Le cache libère le modèle avant la destruction du contexte Raylib.

Contrôle graphique automatisé depuis la racine du dépôt, après compilation et installation du modèle :

```sh
xvfb-run -a python tools/test_linux_ui.py build/native-release/tinytracks build/native-release/fixtures/ui-with-glb
```

Recette du 1er décembre 2026 : GCC C++23, Raylib 6.0 précompilé, Xvfb/Mesa, 14/14 CTest ; deux recettes UI réussies avec le modèle Pastel et avec la scène de repli, après correction de la visibilité du marqueur de picking. Le chargement du GLB est testé par son rendu effectif et le test `tinytracks_model_cache_test` couvre la reconstruction GPU séparément. La compilation complète du dernier HEAD GitHub et la présence du modèle dans un clone neuf restent à recetter.

## Recette de phase 1 Linux depuis une source propre (prioritaire)

Les autres plateformes sont différées. Sous Linux, installer GCC 14+ ou Clang compatible C++23, CMake 3.25+ pour compiler Raylib depuis ses sources, Ninja, Git, Python 3.11+ et les bibliothèques nécessaires au build de Raylib/X11/OpenGL. Installer Xvfb et xauth pour les tests GPU, ainsi que Node.js pour le test du protocole Web simulé. Pour la recette de qualité, installer `clang-format-20` et `clang-tidy-20`. Préparer l'environnement Python du projet (de préférence un venv) :

```sh
python3 -m pip install -r tools/requirements-dev.txt
python3 -m pip install -r tools/requirements-assets.txt
python3 -m pip install Pillow==12.3.0 python-xlib==0.33
```

Le build Linux n'a pas besoin de VTK pour compiler les modèles GLB. Le générateur P0.08 possède un mode `--glb-only` utilisant numpy, scipy et trimesh ; les références ferroviaires V4 ajoutent Shapely pour les traverses coudées. Le mode artistique avec rendus PNG conserve VTK/Pillow. Depuis P3.C, les GLB sont versionnés dans `assets/models/` et distribués avec `assets/` ; sous Linux, CMake régénère deux dioramas et huit fichiers ferroviaires dans le dossier de build uniquement pour vérifier qu'ils sont identiques aux fichiers versionnés. **Aucune archive ni copie manuelle n'est requise.** Le renderer charge les quatre poses statiques indiquées par `assets/rail_catalog.json` ; les deux poses déviées et les deux GLB animés sont déjà distribués pour les tâches suivantes.

Pour utiliser l'archive officielle Raylib précompilée à la place du build source (utile sur une machine sans en-têtes de développement X11), indiquer le dossier avec `--raylib-prebuilt`. Les deux autres options servent uniquement au travail hors ligne :

```sh
python3 tools/recipe_linux.py \
    --raylib-prebuilt /chemin/raylib-6.0_linux_amd64
# En environnement hors ligne, ajouter :
# --json-source /chemin/json-3.12.0 --catch2-source /chemin/Catch2-3.8.1
```

Ce script exige un dossier `build/phase1-linux` **inexistant**. Il configure un build Release Linux neuf, compile toutes les cibles, exécute CTest (règles documentaires, traductions, modèles, cache GPU, UI Xvfb) et vérifie que les dix GLB sont présents auprès de l'exécutable. Pour effectuer réellement le critère P1.01 **depuis GitHub** avec un clone neuf, exécuter depuis un autre checkout :

```sh
python3 tools/recipe_linux.py --clone-dir /tmp/tinytracks-phase1-clean --quality
```

Les paquets Python doivent déjà être installés dans l'interpréteur qui exécutera CMake. Le script ne modifie pas les fichiers du dépôt et refuse de réutiliser un dossier de build existant. `--dry-run` permet d'inspecter les commandes sans créer de clone ni compiler. Les options `--raylib-prebuilt`, `--json-source` et `--catch2-source` sont cumulables avec `--clone-dir`. `--quality` active `TINYTRACKS_FORMAT_CHECK` et `TINYTRACKS_CLANG_TIDY` et rend leurs diagnostics bloquants. CMake préfère les exécutables suffixés `-20` et accepte un chemin explicite via `TINYTRACKS_CLANG_FORMAT_EXECUTABLE` ou `TINYTRACKS_CLANG_TIDY_EXECUTABLE`. LLVM 18 a échoué à analyser les usages de `std::expected` avec libstdc++ 14.

Le binaire `build/phase1-linux/tinytracks` se lance depuis n'importe quel répertoire. Si la recette est exécutée dans un chroot Linux, monter `/proc` dans le chroot avant de lancer les tests. Raylib utilise `/proc/self/exe` pour localiser les assets. Si une ressource semble manquer, vérifier `assets/models/` et le journal dans `build/phase1-linux/fixtures/linux-ui-from-root/game.log`.

### Intégration du catalogue ferroviaire V4 (P2.B)

`tinytracks_rail_assets` exécute les générateurs versionnés de `art/prototypes/p203/` à partir du catalogue JSON partagé. `tinytracks_rail_models` valide les huit conteneurs GLB, l'absence de ressources externes, les clips attendus et, depuis P3.C, l'identité binaire entre cette génération fraîche et les fichiers versionnés distribués. La scène normale assemble droit, courbe, R40 et R104 par leurs ports réels ; le renderer résout chaque modèle par son identifiant de type et applique la pose quantifiée.

Recette Linux du 1er décembre 2026 : génération effective sans VTK, build Release GCC 14.2 avec clang-format/clang-tidy LLVM 20.1.2, **21/21 CTest** sous Xvfb/Mesa. La capture de la vraie fenêtre montre les quatre modèles, les angles et les trois raccords ; elle a été inspectée visuellement. Le cœur Debug passe **15/15 CTest** sous Clang 20.1.2 avec ASan, UBSan et détection de fuites.

### Recette de l'éditeur de rails (P2.C)

La palette n'apparaît que lorsque la hauteur de fenêtre permet de conserver les contrôles caméra lisibles. Un clic choisit un type, `E` ou le bouton dédié tourne l'aperçu par pas de 45°, et Échap revient au mode sélection. Suppr/Retour arrière ou le bouton de suppression retire l'instance sélectionnée. L'aperçu vert indique une pose autorisée ; le rouge signale un port incompatible ou une superposition manifeste. L'aimantation recherche linéairement les ports libres dans un rayon de 0,45 unité et conserve la rotation explicitement choisie.

Recette Linux du 1er décembre 2026 : **22/22 CTest** avec build qualité GCC 14.2/LLVM 20.1.2. La recette X11 injecte de vrais événements souris pour choisir un droit, afficher son aperçu, le poser, tourner l'aperçu suivant, sélectionner la pièce et la supprimer. Les captures verte et posée ont été inspectées visuellement. Les tests sans GPU couvrent aussi l'aimantation compatible, le refus d'une orientation incompatible, la collision polygonale et la sélection. Le cœur Debug passe **16/16 CTest** sous ASan, UBSan et détection de fuites.

### Connexions simples et routes (P2.D)

Le graphe est intégralement reconstruit depuis la liste des instances et le catalogue après chaque pose ou suppression. Chaque route catalogue devient une arête interne ; deux ports absolus compatibles créent une seule arête externe réciproque. La reconstruction refuse qu'un même port rencontre plusieurs voisins et ne conserve aucun index persistant parallèle.

Recette Linux du 1er décembre 2026 : la recette sans GPU assemble huit courbes R72 en boucle fermée, puis un R40 avec un droit sur chaque sortie. Elle vérifie 11 instances, 10 raccords externes exclusifs et 12 routes internes, sans rail manquant. Le build qualité passe **23/23 CTest** et le cœur Debug **17/17 CTest** sous ASan/UBSan avec détection de fuites. Les interactions de pose à la souris restent couvertes par les deux recettes X11 réelles de l'éditeur.

**Recette disponible au 1er décembre 2026 :** configuration CMake et compilation dans un dossier de build neuf, 15/15 CTest sous GCC 14.2/Raylib 6.0 précompilé, rendu et cache GPU sous Xvfb/Mesa, et validation négative des GLB. Cette exécution a été réalisée sur une **copie locale de sources partielle** où le générateur était remplacé par une fixture de copie des modèles précédemment validés ; elle valide le branchement CMake, la distribution et les tests, pas la régénération réelle depuis le HEAD GitHub. Les tâches P1.01, P1.03, P1.08 et P1.13 conservent leurs cases ouvertes jusqu'aux recettes restantes.

### Isolation des tests GPU Linux

Le test de restauration du cache, le test des aiguillages et le test interactif UI utilisent tous Xvfb. Avec `ctest --parallel`, les instances `xvfb-run -a` peuvent entrer en course et tenter d'ouvrir le même écran X11 ; CTest applique désormais la ressource exclusive `tinytracks_gpu_display` à ces tests. Cette correction a été vérifiée sur une copie locale du socle avec GCC 14.2 puis Clang 17 (`-Werror`), 15/15 CTest réussis en parallèle. Les ressources et GLB étaient une fixture préalablement validée, pas encore l'export réel du HEAD GitHub.

### Recette d'un clone Git local indépendant du réseau

`tools/recipe_linux.py --repository file:///chemin/vers/repo --clone-dir /tmp/tinytracks-test` permet de tester exactement le parcours d'un clone Git neuf à partir d'un miroir local. Le paramètre `--repository` conserve par défaut l'URL GitHub publique ; il ne remplace jamais silencieusement le dépôt. **Contrôle du 1er décembre 2026 :** un clone de 66 fichiers depuis un snapshot Git local du socle a été compilé, les deux GLB de référence distribués et 15/15 CTest passés. Le snapshot local utilisait une fixture de modèles précédemment validés ; cette recette ne démontre ni l'export réel du nouveau générateur ni la compilation de HEAD. P1.01/P1.13 restent ouvertes pour la recette GitHub complète.

### Recette instrumentée du cœur

Pour la recette actuelle, installer également les bibliothèques d'exécution des sanitizers du compilateur (par exemple `libclang-rt-20-dev` sous Ubuntu 24.04 pour Clang 20). Dans un dossier de build distinct :

```sh
CXX=clang++-20 cmake --preset native-debug -B build/native-sanitizers -DTINYTRACKS_SANITIZERS=ON
cmake --build build/native-sanitizers
UBSAN_OPTIONS=halt_on_error=1 ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
    ctest --test-dir build/native-sanitizers --output-on-failure
```

Sous Clang 17, une configuration Debug `TINYTRACKS_SANITIZERS=ON` du cœur et des tests sans GPU a été compilée avec `-Werror` et exécutée avec AddressSanitizer/UndefinedBehaviorSanitizer : 11/11 CTest réussis dans la copie locale. Aucun fichier du dernier catalogue ferroviaire non synchronisé dans cette copie n'a été couvert. Les outils `clang-format` et `clang-tidy` sont absents de l'environnement de recette, leurs contrôles restent obligatoires avant clôture P1.03.

## Clôture du chargeur GLB Linux (P1.08, 1er décembre 2026)

Le modèle de référence se résout **relativement au répertoire de l'exécutable**, via `GetApplicationDirectory()` (Raylib 6.0), et non par rapport au répertoire depuis lequel on lance le jeu. Le test `tinytracks_linux_ui_from_root` exécute le même jeu avec `--cwd` pointant sur la racine du dépôt, compare la capture initiale avec celle de `tinytracks_linux_ui` et échoue si le GLB n'est pas trouvé. Les deux tests GPU se partagent la ressource CTest exclusive `tinytracks_gpu_display`.

La régénération P0.08 a été exécutée à partir du véritable fichier versionné `prototype.py` (SHA Git `a8936a09edb97ad13e061b4cd2069c659fd92891`), deux fois, avec résultats binaires identiques à la recette historique P0.08. Le modèle Pastel a SHA-256 `6234741db3a9510f5b3538239fe8c22a056d7dd50831ec28451c3850632f529c` et Twilight `bef8bd4310ea584d9bd399559ae215d716a094f9d6572663c35dc0e99d207edf`. CMake produit et distribue les deux automatiquement, sans ZIP. Sur clone Git local partiel du socle, l'ensemble des tests Linux — y compris deux recettes UI Xvfb, cache GPU et modèles — réussit **16/16**. Le contrôle négatif du nouveau test a été exécuté en renommant temporairement `pastel.glb` : le test a échoué comme prévu, puis le fichier a été restauré.

Limite de portée : le conteneur ne peut pas résoudre `github.com` ; il n'a donc pas été possible de compiler le clone complet du dernier HEAD GitHub. Les tâches P1.01 et P1.13 restent ouvertes. Les outils exécutables `clang-format` et `clang-tidy` ne sont pas installés : seule une analyse complémentaire `clangd --clang-tidy` a été utilisée pour détecter puis corriger une conversion implicite du renderer. P1.03 reste ouverte, les contrôles ne sont pas considérés comme équivalents.

## Recette P1.A depuis un clone GitHub complet (1er décembre 2026)

Le clone HTTPS direct a réussi sous Ubuntu 24.04 x86_64 sous WSL2. Son HEAD correspondait à `e404146cae284a4526bf5e083a8f8763d9b8ec15` sur `origin/main`. La recette Release des corrections a activé `--quality` avec GCC 14.2, LLVM 20.1.2, Raylib 6.0 officiel précompilé, JSON 3.12.0 et Catch2 3.8.1. Le formatage et clang-tidy passent avec diagnostics bloquants. Contrôle documentaire : 48 sources, zéro violation, 10 auto-tests réussis.

Les **18 tests CTest** passent, dont les deux lancements UI avec des répertoires de travail distincts et le cache GPU sous Xvfb/Mesa. Le build Debug distinct du cœur sous Clang 20.1.2 passe **13 tests CTest** avec ASan, UBSan et détection de fuites. Le montage de `/proc` dans le chroot a résolu le premier échec de localisation des assets via `/proc/self/exe` et permis à LeakSanitizer d'inspecter les processus. Aucun test ni diagnostic du projet n'a été désactivé.

### Preuve historique sur l'archive GitHub

**Recette P1.A du 1er décembre 2026 :** archive GitHub complète du commit [`4129378`](https://github.com/Karlos-fr/tinytracks/commit/41293781872827cb7d3add4c7e34ff987a9ce379), 116 fichiers ; `git write-tree` reproduit exactement l'arbre `fe74e2fd851e801c6c3d970e6b7a50e7da718169`. Build Release Linux GCC 14.2 avec Raylib 6.0 officiel précompilé, JSON 3.12.0, Catch2 3.8.1 et génération effective des deux GLB P0.08. Contrôle documentaire : 47 sources, 0 violation, 10/10 auto-tests. CTest : **18/18**, y compris UI Xvfb depuis deux répertoires et cache GPU. Les deux GLB correspondent aux SHA-256 historiques. Le clone direct par HTTPS reste impossible dans le conteneur (DNS), mais l'intégralité des sources GitHub a été vérifiée et compilée hors ligne. Les configurations `TINYTRACKS_FORMAT_CHECK=ON` et `TINYTRACKS_CLANG_TIDY=ON` échouent faute des exécutables correspondants ; P1.A reste ouverte, aucune vérification n'est contournée.

### Reproduire hors ligne à partir d'une archive GitHub

Extraire l'archive dans un dossier neuf. Vérifier le commentaire ZIP (identifiant du commit), puis, dans le dossier extrait, reconstruire l'arbre Git sans modifier les sources :

```sh
git init
git add -f .
git write-tree
git ls-files | wc -l
```

Comparer l'arbre à celui du commit distant via l'API GitHub (pour la recette ci-dessus : `fe74e2fd851e801c6c3d970e6b7a50e7da718169`, 116 fichiers). Cette procédure valide l'intégralité des contenus et modes du commit, pas le transport Git HTTPS.

Installer les dépendances Python épinglées depuis leurs archives locales ; si la distribution source de la grammaire tree-sitter-cpp 0.23.4 est incomplète, récupérer les en-têtes manquants de la version officielle v0.23.4, sans changer le contrôleur du projet. Extraire les dépendances C++ à l'extérieur du dépôt. Exécuter :

```sh
python3 tools/test_coding_rules.py
python3 tools/check_coding_rules.py --root .
python3 tools/recipe_linux.py \
    --raylib-prebuilt /chemin/raylib-6.0_linux_amd64 \
    --json-source /chemin/json-3.12.0 \
    --catch2-source /chemin/Catch2-3.8.1 \
    --jobs 4
```

Résultat : 18/18 CTest en 29,22 secondes, build intégral réussi. SHA-256 des modèles générés : Pastel `6234741db3a9510f5b3538239fe8c22a056d7dd50831ec28451c3850632f529c` ; Twilight `bef8bd4310ea584d9bd399559ae215d716a094f9d6572663c35dc0e99d207edf`. Aucun code source modifié pour réussir la recette. Les contrôles clang-format et clang-tidy restent à exécuter, ainsi que la recette du plateau P1.B.
