# TinyTracks — Plan de réalisation

> Décision du 2 décembre 2026 : pas de réécriture. Remise à plat ciblée du code existant, retour à l'objectif quatre plateformes avec Windows natif comme poste de jeu quotidien, premier train puis validation du rendu avant toute extension.
> Plans figés : [plan historique](https://github.com/Karlos-fr/tinytracks/blob/35a414e2d7793a13e627855d305451f96ec03d52/PLAN_DE_REALISATION.md) et [plan simplifié du 1er décembre](https://github.com/Karlos-fr/tinytracks/blob/e575116/PLAN_DE_REALISATION.md). Ils conservent les décisions et preuves de recette antérieures.

## 1. Vision et périmètre

Un petit bac à sable de trains miniatures en 3D façon jouet, mignon, chaleureux et relaxant. Construire un circuit à la souris ou au doigt, faire rouler une locomotive, basculer les aiguillages et contempler le décor. Pas d'économie, de serveur ni de simulation ferroviaire professionnelle.

- **Plateformes** : Windows, Linux, Android et navigateur Web, avec une seule base de code et une seule logique de jeu.
- **Objectifs de conception** (non mesurés) : 60 FPS visés, simulation à pas fixe de 60 Hz, fonctionnement hors ligne après chargement.
- **Direction artistique** : la 3D façon jouet est retenue. Les modèles de rails générés (V4) en sont la référence ; l'ancienne piste pixel art 2D est abandonnée.
- **Risque principal** : la qualité du rendu et le ressenti des interactions, pas la simulation. Ce risque est traité tôt (phase 5), pas en fin de projet.

La qualité des modèles V4 reste un objectif : traverses qui suivent les courbes, cœur d'aiguillage soigné, mécanisme réellement animé.

## 2. Architecture

- C++23, Raylib, CMake. Simulation indépendante du rendu et testable sans fenêtre ; adaptations plateforme isolées dans `src/platform/` et `platforms/`.
- Plateau plat borné, initialement 128 × 128 unités centrées sur l'origine, 512 rails maximum ; limites provisoires ajustables. Aucun monde infini, découpage dynamique ou streaming.
- Une liste de pièces posées avec identifiant stable, type du catalogue, position et orientation. Un seul catalogue JSON partagé avec le générateur de modèles.
- Construction par ports et routes internes, circulation sur le graphe, déplacement sur des courbes paramétriques. Pas de moteur physique ni de pathfinding pour la première version.
- Shaders écrits d'emblée pour le plus petit dénominateur commun (GLSL ES 3.00 / WebGL2), avec variante desktop seulement si nécessaire.
- Optimiser sur des mesures, pas par anticipation.
- AGENTS.md reste applicable sans dérogation, y compris l'intégralité des règles documentaires.
- Travail exclusivement sur `main`, sans branche (décision du propriétaire).

## 3. Plateformes et recette

| Plateforme | Rôle | Chaîne disponible sur le poste |
|---|---|---|
| Windows | Poste de jeu quotidien, recette manuelle du ressenti | MSVC 2022 Build Tools |
| Linux | Vérification ultérieure (recette automatisée, interface sous Xvfb) | Ubuntu sous WSL2 |
| Android | Vérification ultérieure, au choix du propriétaire | SDK et NDK Android |
| Web | Vérification ultérieure, au choix du propriétaire | Emscripten (emsdk) |

- **Chaque tâche** (décision du propriétaire du 2 décembre 2026) : contrôle AGENTS.md, tests métier, build et CTest sous Windows, lancement du jeu sous Windows lorsque la tâche est graphique. Linux, Android et Web ne sont pas recettés à chaque tâche ; chaque recette indique les plateformes non vérifiées.
- **Matrice des quatre plateformes** : exécutée ultérieurement, au moment choisi par le propriétaire, et au plus tard en phase 9. Session de jeu du propriétaire sous Windows à chaque jalon pour juger le ressenti (agréable, lisible, apaisant).
- La recette complète de chaque portage (stockage, cycle de vie Android, tactile, performances) reste en phase 9.

## 4. Reprise des travaux existants

| Composant | Décision |
|---|---|
| Application, caméra, menu FR/EN, renderer, cache GLB | Conserver |
| Services plateforme, stockage Web, projet Android, presets CMake | Conserver ; remettre en état de build en P3.C |
| Liste des rails, poses, raccords obliques, graphe, éditeur | Conserver ; tests intacts |
| Géométrie cardinale (`track_geometry.hpp`, `world/grid.hpp`) | Conserver : utilisée par `rail_pose.hpp` |
| Monde par zones (`world/world.hpp`, `world/world.cpp`, test associé) | Supprimer en P3.A : jamais raccordé au jeu |
| `GameSession` | Découper en P3.B avant l'ajout des trains |
| Catalogue JSON et générateurs `art/prototypes/p203/` | Conserver ; ajouter les pièces au besoin, sans refaire les modèles validés |

Aucun ancien test n'est supprimé pour masquer un défaut ; seuls disparaissent les tests du code retiré.

## 5. Backlog actif

### Phase 1 — Socle jouable Linux

- [x] P1.A — Build Linux depuis un checkout complet et tests existants ; terminer les contrôles P1.01/P1.03/P1.13. Documenter les blocages réels.

  **Recette Linux du 1er décembre 2026** — Clone HTTPS complet de GitHub sous Linux, à partir de `e404146`. Release avec GCC 14.2 et Raylib 6.0 officiel précompilé, formatage et analyse statique bloquants avec LLVM 20.1.2, génération des deux GLB et **18/18 CTest**, dont l'interface depuis deux répertoires et le cache GPU sous Xvfb. Le cœur Debug passe **13/13 CTest** sous Clang 20.1.2 avec ASan, UBSan et détection de fuites. Le [guide de build](docs/BUILD.md#recette-de-phase-1-linux-depuis-une-source-propre-prioritaire) consigne les commandes et les particularités du chroot. Les critères P1.01, P1.03 et P1.13 sont couverts sur Linux.

- [x] P1.B — Plateau plat borné avec caméra existante ; garder le diorama en démonstration distincte. Recette : pan, zoom, orbite, picking du sol et capture du menu.

  **Recette Linux du 1er décembre 2026** — Le lancement normal affiche le plateau 128 × 128 avec grille, cible caméra bornée et picking limité au plateau ; `tinytracks --demo` conserve le diorama séparément. Le build qualité GCC 14.2/LLVM 20.1.2 passe **18/18 CTest**. Les recettes X11 réelles sous Xvfb/Mesa valident pan, zoom, orbite, picking, menu FR/EN, redimensionnement et fermeture sur le plateau puis sur le diorama. Les captures du plateau, de son marqueur de picking et du diorama ont été vérifiées visuellement.

### Phase 2 — Construire un circuit

- [x] P2.A — Liste simple des rails posés (ajout, retrait, recherche, limites), pose unique et identifiant stable. Recette sans GPU : doublons, limites, positions obliques et retrait.

  **Recette Linux du 1er décembre 2026** — `PlacedRailList` conserve une unique liste linéaire limitée à 512 instances, avec type catalogue, pose quantifiée et identifiant monotone non réutilisé. Les entrées invalides, pivots hors du plateau et poses strictement dupliquées sont refusés par erreurs typées. Le build qualité GCC 14.2/LLVM 20.1.2 passe **19/19 CTest** ; le cœur Debug passe **14/14 CTest** sous Clang 20.1.2 avec ASan, UBSan et détection de fuites. La recette dédiée couvre ajout, recherche, retrait, ordre relatif, limites du plateau, capacité, doublons et position oblique.
- [x] P2.B — Intégrer le petit catalogue GLB existant au build et au renderer ; commencer avec droit, courbe et aiguillage V4. Recette : vrais modèles affichés dans le jeu, angles et raccords visibles.

  **Recette Linux du 1er décembre 2026** — Le build régénère sans VTK les huit GLB V4 depuis le catalogue partagé, contrôle leur format et distribue des copies binaires identiques auprès du jeu. La scène assemble droit, courbe, R40 et R104 par trois raccords calculés depuis leurs ports ; le renderer charge les quatre poses statiques par identifiant et applique leurs orientations quantifiées. Le build qualité GCC 14.2/LLVM 20.1.2 passe **21/21 CTest** et le cœur Debug **15/15 CTest** sous ASan/UBSan avec détection de fuites. La capture X11 réelle sous Xvfb/Mesa montre les quatre vrais modèles, leurs angles, les branches et les raccords ; elle a été vérifiée visuellement.
- [x] P2.C — Palette FR/EN, aperçu, rotation, clic pour poser, sélectionner et supprimer ; aimantation sur port libre et refus des poses incompatibles ou manifestement superposées. Pas de transaction générique.

  **Recette Linux du 1er décembre 2026** — La palette bilingue pilote les quatre types V4, un aperçu vert/rouge, la rotation par pas de 45°, la pose, la sélection et la suppression. L'aimantation recherche les ports libres compatibles dans la liste simple ; une orientation proche incompatible et les intersections polygonales non raccordées sont refusées. Le build qualité GCC 14.2/LLVM 20.1.2 passe **22/22 CTest**, dont une recette X11 réelle de toute la séquence souris. Les captures de l'aperçu valide et de la pièce posée ont été vérifiées visuellement. Le cœur Debug passe **16/16 CTest** sous ASan/UBSan avec détection de fuites.
- [x] P2.D — Connexions simples entre ports et routes internes. Recette : construire à la souris un ovale et une dérivation, sans rail manquant ni chevauchement manifeste.

  **Recette Linux du 1er décembre 2026** — Le graphe reconstruit les routes internes et les raccords externes réciproques après chaque édition, avec exclusivité de chaque port. La recette métier assemble un ovale fermé de huit courbes et une dérivation R40 reliée à deux droits : 11 instances, 10 raccords externes et 12 routes internes, sans rail manquant. Les interactions de pose restent exercées par les recettes souris X11 réelles. Le build qualité GCC 14.2/LLVM 20.1.2 passe **23/23 CTest** ; le cœur Debug passe **17/17 CTest** sous ASan/UBSan avec détection de fuites.

L'ancienne P2.E (variantes du catalogue) est réduite à l'aiguillage gauche et déplacée en P4.A.

### Phase 3 — Remise à plat et quatre plateformes

- [x] P3.A — Supprimer le monde par zones (`world/world.hpp`, `world/world.cpp`, `tests/unit/world_test.cpp`) et ses cibles CMake. Recette : build et CTest Windows et Linux sans régression des autres tests.

  **Recette du 2 décembre 2026** — Les trois fichiers et la cible `tinytracks_world_tests` sont retirés ; `world/grid.hpp` et `world/flat_board.hpp` restent. Contrôle documentaire : 58 fichiers, 0 violation, 10/10 auto-tests. Linux, chroot Ubuntu 24.04 sous WSL2 (`CC=gcc-14 CXX=g++-14`, le chroot n'ayant pas de compilateur par défaut) : `tools/recipe_linux.py --quality` avec GCC 14.2, LLVM 20.1.2 et Raylib 6.0 précompilé passe **22/22 CTest**, dont les deux interfaces Xvfb et les dix GLB ; seul le test supprimé manque par rapport aux 23 de P2.D. Le build Debug du cœur sous ASan/UBSan n'a pas été rejoué. Windows MSVC 2022 : **16/17 CTest** ; `tinytracks_core_tests` n'est pas lancé car son exécutable échoue à la liaison (`LNK2019` sur `Catch::StringMaker<std::string_view>::convert` dans `project_info_test.cpp`). Cet échec est antérieur et sans lien avec la suppression ; il est traité en P3.C.
- [x] P3.B — Découper `GameSession` : contrôleur d'édition (palette, aperçu, pose, sélection, suppression) et emplacement de la simulation à pas fixe dans `src/simulation/`, avec un orchestrateur réduit. Comportement inchangé. Recette : tests existants, nouveaux tests du contrôleur d'édition, recette souris Linux.

  **Recette du 2 décembre 2026** — `editor::EditorController` possède catalogue, circuit et graphe, et applique palette, rotation, aperçu, pose, sélection, suppression et annulation ; `simulation::Simulation` reçoit les pas fixes de l'horloge ; `GameSession` ne fait plus que répartir l'image entre ces modules, la caméra et le menu. Le nouveau test `tinytracks_editor_controller_tests` couvre index de palette invalide, rotation, aperçu libre, capturé, hors plateau ou refusé pour chevauchement, pose, sélection, suppression, annulation, aimantation sur le circuit de présentation et reconstruction du graphe après pose et retrait. Contrôle documentaire : 62 fichiers, 0 violation. Linux, chroot Ubuntu 24.04 sous WSL2 : `tools/recipe_linux.py --quality` (GCC 14.2, clang-format et clang-tidy LLVM 20.1.2 bloquants) passe **23/23 CTest**, dont la recette souris X11 complète de l'éditeur depuis deux répertoires. Windows MSVC 2022 : **17/18 CTest**, seul `tinytracks_core_tests` n'est pas lancé à cause de l'échec de liaison Catch2 antérieur (P3.C) ; un dépassement de délai isolé de `tinytracks_link_probe` juste après une nouvelle liaison de l'exécutable ne s'est pas reproduit sur deux exécutions suivantes. Le build Debug du cœur sous ASan/UBSan et le lancement interactif sous Windows n'ont pas été exécutés.
- [x] P3.C — Rétablir la matrice : build Windows natif (MSVC) avec CTest entièrement vert, dont la liaison Catch2 de `tinytracks_core_tests`, et lancement du jeu ; build Android (APK lancé sur émulateur ou appareil) ; build Web (page lancée dans un navigateur) ; Linux sous WSL2. Documenter les commandes réellement exécutées dans `docs/BUILD.md`. Recette : plateau et rails affichés sur les quatre plateformes, écarts consignés.

  **Recette du 2 décembre 2026** — Les dix GLB sont désormais versionnés dans `assets/models/` et distribués avec `assets/` par tous les builds ; les générateurs de `art/` ne servent plus au build, seulement au contrôle Linux d'identité binaire. Corrections : Catch2 compilé en C++23 sous MSVC (liaison de `tinytracks_core_tests`), jeu Android lié à `GLESv3`, `tools/build_local.py` résout `gradle.bat`. **Windows** MSVC 2022 : **19/19 CTest**, dont le cache GPU ; le jeu affiche plateau, menu et rails, lancé depuis son dossier et depuis `C:\Windows` (captures vérifiées). **Linux**, chroot Ubuntu 24.04 sous WSL2 : `tools/recipe_linux.py --quality` passe **23/23 CTest**, dont la recette souris X11 et l'identité binaire des GLB versionnés avec une génération fraîche. **Web**, emsdk 7.0.0 et Chrome 158 local : plateau, menu et rails affichés, WebGL2 actif, aucune erreur console (capture vérifiée) ; interactions et IndexedDB réel non vérifiés. **Android**, émulateur API 37 : l'APK se construit et contient les dix GLB, mais le jeu se ferme au démarrage car le renderer cherche les GLB sur le système de fichiers alors qu'Android ne les expose que par l'`AAssetManager` ; correction reportée en P9.A avec la recette Android, conformément à la décision de recetter uniquement Windows. Formatage non vérifiable sous Windows, vérifié par la recette Linux.

Jalon : même jeu qu'en P2.D sur les quatre plateformes, avec un code prêt à recevoir la simulation.

### Phase 4 — Faire rouler le train

- [x] P4.A — Remettre le kit de rails d'équerre sur la géométrie LEGO/TrixBrix (décision du 2 décembre 2026), en remplacement des quatre références V4 dont les rayons valaient la moitié de leur nom et dont la courbe faisait 45°. Échelle : 1 unité = 8 studs. Cinq pièces : droit 16 studs ; courbe R40 (rayon 40 studs à l'axe de la voie) de 22,5°, 16 par cercle ; aiguillages gauche et droit à branche déviée R40 de 22,5°, animés (lames, tringle, levier) ; croisement 90° de 16 × 16 studs. Une demi-traverse à chaque extrémité de pièce, de sorte que deux pièces raccordées forment une seule traverse. Écartement des rails mesuré et documenté. Rotation de pose par pas de 22,5°. Seuls des faits géométriques sont repris (dimensions, angles), aucun fichier de BlueBrick, de sa bibliothèque TrixBrix ni de TrixBrix ; aucun nom ni marque LEGO/TrixBrix dans le jeu. Catalogue, générateurs de `art/prototypes/` et GLB versionnés mis à jour ensemble. Recette : tests métier (cercle de 16 courbes fermé, aiguillage suivi d'une courbe inverse donnant une voie parallèle, croisement à deux routes indépendantes, demi-traverses jointives), recette Windows avec capture du jeu montrant les cinq pièces assemblées.

  **Recette Windows du 2 décembre 2026** — Catalogue de cinq pièces (`rail.straight`, `rail.curve_r40`, `rail.turnout_r40_left`, `rail.turnout_r40_right`, `rail.crossing_90`), validé en Python (5 définitions, 20 mutations rejetées) et en C++ (familles `turnout` gauche/droite et `crossing`). Aiguillage : voie directe de 4 unités, sortie déviée à ±1,1206 unité. Les neuf GLB ont été régénérés par les scripts de `art/prototypes/p203/` dans le chroot Linux, utilisé comme outil de fabrication et non comme recette ; le contrôle Linux d'identité binaire n'a pas été exécuté. Palette de cinq boutons et rotation par 22,5°. MSVC 2022 : contrôle documentaire 62 fichiers et 0 violation, **19/19 CTest**, dont le cercle de 16 courbes fermé, les évitements gauche et droit parallèles à 1,5012 unité, le croisement à deux routes indépendantes et le symétrique exact gauche/droite. Le jeu, lancé depuis son dossier et depuis `C:\Windows`, affiche les cinq pièces assemblées ; la capture agrandie montre des traverses régulières sans doublon aux raccords. Formatage clang-format appliqué. Écartement de 0,36 unité conservé comme valeur de conception, faute de mesure sourcée. Linux, Android et Web non vérifiés.
- [x] P4.A2 — Section de voie aux cotes LEGO (décision du 2 décembre 2026), sources : page « Track Geometry » et schéma des cotes de L-Gauge, fichiers LDraw officiels 53401 et 53400. Écartement de 40 mm entre axes des rails (5 studs, 0,625 unité), traverses de 64 mm (8 studs, 1 unité) et 16 mm d'épaisseur (2 studs), espacées de 32 mm (4 studs, 0,5 unité), ornière de 3 mm ; profil du rail inchangé. Le cœur des aiguillages est généralisé au cas où le rail intérieur de la branche croise la voie directe après l'arc. Catalogue, validateurs, générateurs, GLB, empreintes et tests mis à jour ensemble. Recette : validations Python/C++, contrôles des générateurs, tests métier existants, recette Windows avec capture.

  **Recette Windows du 2 décembre 2026** — Catalogue passé à l'écartement 625 millièmes, traverses de 1 unité espacées de 0,5 unité, empreintes de 1 unité de large ; validateur Python (5 définitions, 20 mutations rejetées) et constante C++ `kRailGauge` alignés. Le cœur se situe désormais dans l'alignement après l'arc (croisement à 2,84 unités le long de la branche) ; le calcul `frog_position` du validateur est partagé avec le générateur. Les neuf GLB ont été régénérés dans le chroot Linux, utilisé comme outil de fabrication, avec tous leurs contrôles internes (étanchéité, espacement, appuis, ports). MSVC 2022 : contrôle documentaire 62 fichiers et 0 violation, **19/19 CTest** sans modification des tests métier. Le jeu, lancé depuis `C:\Windows`, affiche les cinq pièces aux nouvelles proportions (capture agrandie vérifiée). Hauteur du rail non confirmée par les sources. **Correction du même jour** après retour du propriétaire (traverses trop fines) : épaisseur des traverses portée de 8 à 16 mm le long de la voie (0,25 unité), d'après les sous-pièces LDraw 53401s01/53401s02, qui confirment aussi leur longueur de 64 mm ; GLB régénérés, 19/19 CTest et capture du jeu vérifiée. **Seconde correction** après retour du propriétaire sur le raccord aiguillage–croisement : les traverses de la voie directe de l'aiguillage sont réparties régulièrement après la partie commune (dernier pas 0,40 au lieu de 0,30), et le croisement a désormais un centre vide entouré d'un cadre de traverses, comme chez TrixBrix ; 19/19 CTest et capture agrandie vérifiée. Linux, Android et Web non vérifiés.
- [x] P4.B — Position, tangente et longueur sur les routes du kit : droite, arc, composition d'aiguillage. Continuité et sens inverse vérifiés.

  **Recette Windows du 2 décembre 2026** — Chaque route du catalogue porte désormais son point et son cap de départ et une suite de tronçons (droite ou arc), déduits de « geometry » par le parseur, qui refuse une route dont la fin ne tombe pas sur son port d'arrivée. Le module `railway/route_geometry` fournit longueur, échantillon local et échantillon monde (position et direction), dans les deux sens ; une distance négative, non finie ou au-delà de la longueur est refusée par `std::expected`. Le test `tinytracks_route_geometry_tests` couvre départ et arrivée de chaque route sur ses ports dans les deux sens, longueurs (droit 2, courbe 5π/8, branches, croisement), continuité de position et de direction aux 16 raccords du cercle et longueur totale 2π·5, symétrie du sens inverse, rayon au milieu de la courbe, cas invalides et refus d'un catalogue incohérent. Contrôle documentaire 65 fichiers et 0 violation, **20/20 CTest** sous MSVC 2022, formatage clang-format appliqué. Linux, Android et Web non vérifiés.
- [x] P4.C — Une locomotive visible posée sur la voie : démarrage, arrêt, vitesse en unités/s, marche arrière ; suit la route et s'arrête aux extrémités libres.

  **Recette Windows du 2 décembre 2026** — Module `simulation/train` : curseur de voie qui passe d'une pièce à l'autre par les raccords du graphe (aiguillages figés sur leur état initial jusqu'à P6.A), locomotive de 3,5 unités avec vitesse et consigne signées en unités/s (accélération 1,5 u/s², maximum 3 u/s), arrêt exact quand l'extrémité du train atteint une voie libre, retrait puis nouvelle pose si son rail est supprimé. Les modèles sont séparés en caisse sans bogies, bogie commun et essieu monté : chaque bogie suit l'orientation de la voie sous lui et les quatre essieux tournent d'un angle égal à la distance parcourue divisée par le rayon de roue. Commandes clavier : flèche haut, flèche bas (jusqu'à la marche arrière) et Espace ; ligne d'état traduite. Le test `tinytracks_train_tests` couvre le cercle de 16 courbes sans arrêt et à bogies sur le cercle, l'arrêt aux deux bouts d'une ligne, la traversée d'un aiguillage dans les deux sens et d'un croisement, les commandes, la pose refusée, le retrait, la position de la caisse, des bogies et des essieux et l'angle de roulis. Contrôle documentaire 69 fichiers et 0 violation, **21/21 CTest** sous MSVC 2022, formatage clang-format appliqué. Jeu lancé et piloté au clavier : la locomotive accélère à 2 u/s, suit la courbe, l'aiguillage et le croisement, puis s'arrête seule en bout de voie (captures vérifiées). Non vérifié : rotation des roues à l'œil (bogies masqués par la caisse à la caméra par défaut), commande tactile absente, positions non interpolées entre deux pas. Linux, Android et Web non vérifiés.


### Interface « cosy juicy chill » (décision du propriétaire du 2 décembre 2026)

Remplacer l'interface de mise au point par une interface douce, vivante et apaisante : police arrondie, palette chaleureuse, coins arrondis, animations courtes à rebond, aucune information inutile à l'écran. Tâches successives, chacune recettée sous Windows et validée par le propriétaire.

- [x] P4.D — Thème et barre d'outils : police Fredoka (OFL, versionnée avec sa licence), palette et widgets arrondis animés ; suppression du panneau gauche, des boutons de caméra et du texte d'état ; caméra entièrement à la souris avec amorti ; petit bouton rond en haut à gauche qui déplie une barre d'outils imagée (vignettes 3D des pièces rendues depuis leurs modèles, rotation, suppression) avec info-bulles traduites.

  **Recette Windows du 2 décembre 2026, validée par le propriétaire** — Modules `ui/theme`, `ui/tween` (ressorts amortis, easeOutBack, fondus) et `ui/toolbar` (disposition, capture du pointeur, animations, info-bulles) sans Raylib ; l'ancien menu est supprimé. Police Fredoka chargée à 64 px, vignettes 3D des pièces rendues au démarrage depuis leurs GLB, bouton rond qui déplie la barre avec rebond, tuiles à ressort, anneau miel qui respire sur la pièce active, info-bulles traduites en fondu, Supprimer grisé sans sélection ; aperçu de pose sauge ou rose terre et rail sélectionné en miel. Caméra à la souris seule (clic droit orbite, clic du milieu déplacement, molette vers le curseur) avec amorti ; ligne d'état du train retirée en attendant P4.G. Contrôle documentaire 75 fichiers et 0 violation, **23/23 CTest** dont `tinytracks_toolbar_tests`, formatage clang-format appliqué ; captures FR/EN vérifiées. `tools/test_linux_ui.py` réécrit pour la nouvelle disposition sans être exécuté ; Linux, Android et Web non vérifiés. **Complément du même jour** (demande du propriétaire) : rotation de la pièce à poser à la souris par clic droit bref (un clic droit glissé reste l'orbite, sans mouvement parasite de la caméra), par quart de tour, comme E et le bouton Tourner ; Maj donne un pas fin de 22,5° ; l'aperçu pivote par ressort au plus court chemin. 23/23 CTest avec les nouveaux cas d'entrée et de rotation ; vérifié en jeu sur captures avant, pendant et après le pivot.
- [x] P4.E1 — Aimantation intelligente à la pose (décision du propriétaire du 2 décembre 2026) : loin de toute voie, la pièce suit la rotation choisie ; près d'un port libre (rayon d'environ 1 unité), elle calcule tous ses raccords possibles (chacun de ses ports sur ce port libre), écarte ceux qui chevauchent, retient le plus proche du pointeur et s'y oriente seule ; le clic droit fait alors défiler les variantes valides. Ports libres proches signalés par un point miel pulsant, accroche de l'aperçu avec glissement et rebond, petit « clac » visuel à la pose.

  **Recette Windows du 2 décembre 2026, validée par le propriétaire** — `railway/rail_editor` : `findFreePorts` (port sans raccord externe dans le graphe) et `magnetOptions` (chaque port de la pièce aligné sur le port libre, variantes hors plateau, ambiguës ou chevauchantes écartées, variantes identiques fusionnées, ordre stable du catalogue) ; `preparePlacement` conservé en repli. L'éditeur vise le port libre le plus proche à moins d'une unité, choisit la variante dont la pièce est du côté du pointeur et fait défiler les variantes au clic droit, E ou Tourner ; sans variante valide, retour à la pose libre. Points miel pulsants sur les ports libres proches, glissement et rebond de l'aperçu à l'aimantation, rebond et anneau à la pose. Contrôle documentaire 75 fichiers et 0 violation, **23/23 CTest** avec les nouveaux cas (aiguillage sous sept rotations libres, variantes de courbe, côté du pointeur, chevauchement, port raccordé, raccord créé), formatage clang-format appliqué ; captures vérifiées. Limite : seul le port libre le plus proche est essayé. Linux, Android et Web non vérifiés. **Complément du même jour** (demande du propriétaire) : recliquer sur la pièce tenue ou replier la barre d'outils repose la pièce en main, sans perdre la sélection ; 23/23 CTest avec les nouveaux cas de session et d'éditeur.
- [x] P4.E2 — Sélection simple et multiple (clic, Maj+clic, rectangle sur le sol vide), contour miel ; déplacement par glisser d'une pièce ou d'un groupe soulevé avec ombre, décroché de ses voisines et raccroché par la même aimantation, quart de tour au clic droit pendant le glissement ; pose avec rebond si l'emplacement est valide, retour en douceur à l'origine sinon ; suppression de la sélection ; pièces portant la locomotive non déplaçables, avec un petit refus animé. Le déplacement simple prévu en P7.B est réalisé ici.

  **Recette Windows du 2 décembre 2026, validée par le propriétaire** — `PlacedRailList::moveRails` remplace des poses de façon atomique en conservant les identifiants ; `railway/rail_editor` fige une scène de déplacement de groupe, transforme le groupe de façon rigide, cherche les paires de ports libres groupe/circuit et valide la pose (plateau, chevauchement, raccords non ambigus) ; `Train::occupiedRails` donne les pièces sous la locomotive. L'éditeur gère une sélection ordonnée (clic, Maj+clic, rectangle projeté par la caméra), la suppression multiple et le déplacement (début, mise à jour, quart de tour, pose ou retour, annulation par Échap) ; pièces portant la locomotive refusées avec secousse. Groupe soulevé avec ombre, aimantation avec points miel et rebond, retour amorti sans rebond, rectangle miel translucide. Contrôle documentaire 75 fichiers et 0 violation, **23/23 CTest** avec les nouveaux cas de sélection, suppression, déplacement libre et aimanté, retour, rotation et locomotive ; formatage clang-format appliqué ; captures vérifiées. Limites : un groupe aimanté ne fait pas défiler de variantes, rectangle et glissement à la souris seulement, `tools/test_linux_ui.py` non mis à jour. Linux, Android et Web non vérifiés.
- [x] P4.E3 — Copier-coller d'un groupe de pièces qui suit la souris en fantôme puis se pose avec l'aimantation intelligente.

  **Recette Windows du 2 décembre 2026, validée par le propriétaire** — `PlacedRailList::addRails` ajoute un lot tout ou rien ; `makeGroupPasteScene` réutilise la logique de groupe de P4.E2 sans pièce d'origine. L'éditeur copie la sélection (types et poses relatives au centre du groupe, ordre stable) et colle un fantôme qui suit le pointeur, s'aimante, tourne au quart de tour et se pose avec de nouveaux identifiants ; le fantôme reste en main comme un tampon et s'enchaîne au bout de la copie posée (comportement validé par le propriétaire). Exclusivité palette, déplacement et collage ; Ctrl+C, Ctrl+V et tuiles Copier et Coller à icônes dessinées, avec info-bulles traduites ; clin d'œil miel à la copie, secousse au refus. Contrôle documentaire 75 fichiers et 0 violation, **23/23 CTest** avec les nouveaux cas, formatage clang-format appliqué ; captures vérifiées. Linux, Android et Web non vérifiés.
- [ ] P4.F — Menu Options ouvert par Échap (Échap annule d'abord l'outil en cours) : langue et réaffectation des touches clavier, réglages sauvegardés séparément du monde.
- [ ] P4.G — Compteur de vitesse « juicy » dans un coin, à l'image d'un cadran de locomotive : aiguille amortie, indication de marche arrière, petite fumée animée selon la vitesse.

Jalon : une locomotive tourne sur un ovale construit à la souris ; session de jeu sous Windows.

### Phase 5 — Essai de rendu

- [ ] P5.A — Rendu façon jouet (décisions du propriétaire du 2 décembre 2026). Concept : des trains miniatures posés dans des décors du quotidien, à l'échelle du jouet, en intérieur comme en extérieur. Shaders compatibles WebGL2 dès l'écriture. Étapes, chacune validée sur captures avec mesure du FPS :
  1. Shader d'éclairage stylisé : ambiance à deux tons (ciel chaud, sol plus froid), soleil doré en éclairage enveloppant (half-Lambert), liseré lumineux ; aspect plastique brillant d'après la rugosité des GLB (métal mat pour rails et roues). Pas de PBR physique complet.
  2. Ombres projetées douces par carte d'ombre du soleil, filtrée (PCF), centrée sur la zone visible ; ombres de contact sous véhicules et traverses ; occlusion ambiante précalculée dans les générateurs plutôt que SSAO.
  3. Flou de maquette (tilt-shift) en bande d'écran, étalonnage chaud, vignettage discret, lissage MSAA. La caméra reste orthographique et libre comme aujourd'hui.
  4. Décors-supports remplaçant le plateau vert uni et sa grille (grille visible seulement en construction) : intérieurs (table en bois et tapis de feutrine, sol de chambre avec parquet et tapis) et extérieurs (par exemple jardin, bac à sable, terrasse), au choix du joueur.
  Halo lumineux (bloom) réservé aux ambiances de nuit (P8.B).
- [ ] P5.B — Ressenti des interactions : animations de pose avec rebond, emboîtement, retour visuel de la sélection, accélération et freinage doux de la locomotive. Idées retenues le 2 décembre 2026, à traiter plus tard : pièce posée qui tombe de quelques centimètres et rebondit avec un « clac », petites bouffées de poussière à la pose, fumée de la locomotive, aperçu de pose qui ondule doucement.

Jalon : décision explicite du propriétaire sur la direction visuelle obtenue avec Raylib (poursuivre ou ajuster), captures et mesure du FPS sous Windows ; les shaders restent écrits compatibles WebGL2.

### Phase 6 — Aiguillages et circuit de démonstration

- [ ] P6.A — Clic sur aiguillage, deux états stables et transition animée des lames, tringle et levier ; refuser la bascule sous la locomotive et l'entrée pendant la transition. Vérifier les deux sens et les deux branches dans le jeu.
- [ ] P6.B — Circuit de démonstration accessible ; cinq minutes de circulation continue, deux branches, marche arrière et extrémité ouverte. Premier wagon seulement après fonctionnement de la locomotive.

  **Avancement du 2 décembre 2026 (non coché)** — À la demande du propriétaire, le jeu démarre sur un circuit d'essai reproduisant sa photo de circuit réel : boucle fermée de 75 pièces (32 droits, 40 courbes R40, 3 croisements) qui se recoupe trois fois, construite par `railway/demo_circuit` et vérifiée par `tinytracks_demo_circuit_tests` (composition, 78 raccords sans extrémité libre, plus de deux tours de train sans arrêt). Restent pour P6.B : deux branches, marche arrière et extrémité ouverte dans le même circuit, et la recette des cinq minutes.

**Jalon prioritaire : premier jeu réellement jouable** sous Windows.

### Phase 7 — Confort

- [ ] P7.A — Sauvegarde et chargement JSON versionné, validation et reconstruction des connexions ; refus des données invalides sans détruire la partie en cours. Stockage via les services existants, dont IndexedDB sur le Web.
- [ ] P7.B — Annuler/rétablir poses, suppressions et déplacements (le déplacement lui-même est réalisé en P4.E2).

### Phase 8 — Décor, ambiance et son

- [ ] P8.A — Décors originaux : arbres, maisons, gares, tunnels et ponts décoratifs si utiles ; terrain et palette. Objets du quotidien géants à l'échelle des trains, cohérents avec les décors-supports de P5.A (livres, tasses, crayons, pots de fleurs, cailloux, etc.).
- [ ] P8.B — Cycle jour/nuit, pluie et neige simples, lumières des fenêtres et des locomotives, mode contemplation.
- [ ] P8.C — Sons de train, de pose et de bascule, ambiance facultative et réglages.
- [ ] P8.D — Variantes de locomotives et wagons, décorations saisonnières et guirlandes.

### Phase 9 — Distribution et évolutions

- [ ] P9.A — Recette complète de chaque plateforme (stockage, cycle de vie Android, tactile, performances mesurées) et optimisation des seuls goulots constatés. Inclut le chargement des assets Android par l'`AAssetManager`, écart constaté en P3.C.
- [ ] P9.B — Paquets distribuables avec assets pour Windows, Linux, Android et Web.
- [ ] P9.C — Étendre selon les besoins : catalogue multi-rayons, S, croisements, communications, ponts et rampes fonctionnels, plusieurs trains, signalisation et automatismes. Index spatial uniquement si les mesures l'exigent.

## 6. Recette et traçabilité

Une tâche à la fois, avec résultat concret. Contrôle AGENTS.md, tests métier, build local, recette réelle de l'interaction lorsque graphique, puis commit sur `main` et mise à jour du backlog. Les preuves isolées historiques ne valident pas l'intégration. Aucune nouvelle tâche n'est cochée par ce recadrage.

Correspondance avec le plan du 1er décembre : P2.E → P4.A (réduite) ; P3.A/P3.B → P4.B/P4.C ; P3.C/P3.D → P6.A/P6.B ; P4.A/P4.B → P7.A/P7.B ; P4.C → P8.A ; P5.A/P5.B/P5.C → P8.B/P8.C/P8.D et, pour le rendu et le ressenti, P5.A/P5.B ; P6.A/P6.B/P6.C → P9.A/P9.B/P9.C. Les éléments reportés ne sont ni cochés ni perdus.

La prochaine étape est P5.A.
