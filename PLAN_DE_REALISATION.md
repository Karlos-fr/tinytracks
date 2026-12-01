# TinyTracks — Besoin, architecture et plan de réalisation

> Statut : phase 0 clôturée, phase 1 Linux 11/14 tâches validées, trois ouvertes (P1.01, P1.03, P1.13) — 1er décembre 2026.
> Dépôt : https://github.com/Karlos-fr/tinytracks
> Description : A cozy cross-platform 3D railway sandbox. Build your own miniature tracks, control toy trains, decorate your world and enjoy dynamic weather, day-night cycles and warm lighting. Built with modern C++.

**Décision de développement du 1er décembre 2026 — priorité Linux :** les prochaines implémentations, compilations, tests graphiques et recettes d'intégration sont réalisées d'abord sur Linux natif. Windows, Android et WebAssembly restent des cibles de portage futures, sans exigence de recette simultanée pour les tâches en cours. Les validations multi-plateformes de la phase 0 restent des résultats historiques, mais ne sont pas à reproduire à chaque incrément. Les critères de tâches qui exigent « quatre cibles », « souris/tactile sur toutes les plateformes » ou une recette équivalente sont **reportés pour les autres plateformes**, pas déclarés accomplis. Une tâche ne peut être cochée pour son périmètre Linux que si sa recette Linux et ses critères fonctionnels correspondants sont vérifiés ; les écarts de portage restent à tracer. Le projet conserve une architecture portable, sans introduire volontairement de dépendance Linux dans le cœur métier.

**Décision sur les assets :** les modèles GLB utilisés par le jeu doivent être installés sous `assets/models/` et intégrés à la distribution/build Linux, avec génération reproductible depuis les scripts versionnés. Les archives ZIP sont uniquement des artefacts temporaires de recette, pas le mécanisme de livraison du jeu. La validation de format seule ne remplace ni le chargement GPU ni l'affichage effectif dans la scène.

Ce document est le référentiel fonctionnel, technique et le backlog initial du projet. Les tâches sont identifiées, ordonnées par dépendances et associées à des critères de validation. Les cases ne sont cochées qu'après réalisation et recette ; aucune fonctionnalité n'est considérée comme développée à ce stade.

## 1. Vision et principes

TinyTracks est un bac à sable ferroviaire en véritable 3D low poly, vu principalement du dessus, dans lequel le joueur construit, anime et contemple son propre circuit de trains miniatures. L'univers évoque des jouets en plastique, des pièces emboîtables, un petit village miniature et une ambiance chaleureuse. Il n'imite pas une marque de jouets particulière.

La boucle fondamentale est : choisir une pièce → la poser → raccorder le circuit → ajouter un train → le piloter → modifier les aiguillages → décorer → changer l'ambiance → contempler et agrandir.

Principes non négociables :
- Simplicité d'utilisation, prise en main immédiate, plaisir sans objectif imposé.
- Aucun budget virtuel, économie, progression obligatoire, gestion de population ou compte utilisateur.
- Construction libre et réversible, sans chronomètre ni pénalité.
- Un seul code source C++ pour le jeu, la simulation, l'éditeur, le rendu et l'UI ; adaptations techniques minimales pour les plateformes.
- Windows, Linux, Android et navigateur WebAssembly traités comme des cibles dès le premier prototype.
- Multilingue dès le premier écran ; français et anglais livrés initialement.
- Fonctionnement local sans serveur de jeu ni télémétrie obligatoire.
- Priorité à la qualité visuelle, au ressenti des interactions et à la fluidité plutôt qu'au nombre de fonctionnalités.

### 1.1 Validation du cadrage — P0.01

**Décision du 1er décembre 2026 :** à la suite de l'accord du propriétaire pour démarrer la phase 0, la vision et le périmètre ci-dessous constituent la référence de développement. Les choix techniques nécessitant une expérimentation restent provisoires ; leur validation relève des tâches P0.02 à P0.11.

**MVP retenu (jalon P4) :**
- Un bac à sable ferroviaire 3D low poly, toy-like, avec des modèles originaux produits dans le cadre du projet.
- Un terrain plat extensible, une caméra orthographique manipulable (déplacement, zoom et orbite), souris/clavier et tactile.
- Un éditeur permettant de créer et modifier un circuit ouvert ou fermé : rails droits, courbes, aiguillages, croisements et butoirs ; aimantation, rotation, suppression et annulation/rétablissement.
- Une locomotive pilotable (démarrage, arrêt, vitesse, marche arrière, phares et sifflet), aiguillages manuels, circulation continue et arrêt sûr aux extrémités.
- Premiers décors, éclairage, cycle jour/nuit, pluie et neige de base, retours visuels et sonores ; les guirlandes de Noël et la finition zen complète restent prévues en P5.
- Interface et aide en français et anglais dès le socle, réglages et sauvegarde locale de plusieurs mondes.
- Windows, Linux, Android et WebAssembly dès le socle, logique C++ commune, un seul backend graphique initial, contrôles et recettes exclusivement locaux sans GitHub Actions.

**Hors MVP mais conservé dans le projet :** composition de rames, circulation simultanée de plusieurs trains, prévention des collisions entre trains, signalisation, ponts et tunnels, terrain enrichi, gares interactives, export/import portable, guirlandes avancées et mode contemplation complet (P5/P6). Automatisation d'itinéraires, relief avancé, caméra embarquée, défis et langues supplémentaires sont des évolutions facultatives (P8).

**Exclusions du projet initial :** économie, progression obligatoire, multijoueur, compte utilisateur, serveur indispensable, simulation ferroviaire professionnelle, moteur physique généraliste, backends Vulkan/DirectX/WebGPU développés en parallèle. Le mode bureau animé et le partage communautaire ne font pas partie du jeu initial.

**Critères de recette du cadrage :**
- [x] Vision et boucle de jeu cohérentes avec le besoin exprimé.
- [x] Périmètre du MVP et fonctionnalités reportées distingués.
- [x] Exclusions et quatre plateformes cibles explicites.
- [x] Direction artistique, production interne des modèles, caméra, multilingue et contrôles locaux pris en compte.
- [x] Risques et choix techniques à valider identifiés, sans les déclarer résolus.

**Résultat :** cadrage validé ; aucune validation de compilation, de performance ou de rendu n'est déduite de cette tâche documentaire. La licence, les versions définitives des outils, les appareils de référence et les paramètres précis de rendu restent à déterminer dans leurs tâches respectives. Réaliser les tâches de phase 0 une à une, cocher une tâche uniquement après vérification de son livrable et de ses critères, puis s'arrêter avant la suivante.

## 2. Périmètre fonctionnel

Priorités : M = MVP jouable ; V1 = première version complète ; E = évolution facultative. Toutes les fonctions proposées sont recensées, mais certaines sont reportées pour éviter de surcharger le socle.

### 2.1 Construction et édition

| ID | Besoin | Priorité |
|---|---|---|
| F-001 | Créer un monde vide, ouvrir un monde existant ou partir d'un exemple. | M |
| F-002 | Grille magnétique masquable ; placement sur grille ou raccord magnétique exact à un port, y compris hors grille ; prévisualisation translucide, orientations par pas de 11,25° et indicateur de validité. | M |
| F-003 | Rails droits, courbes, aiguillages gauche/droite, croisements à niveau et butoirs. | M |
| F-004 | Rotation, pose, sélection, déplacement et suppression des pièces ; annuler/rétablir ; confirmation pour les opérations destructives globales. | M |
| F-005 | Construire un circuit fermé, une voie ouverte, des bifurcations et des boucles alternatives. Les extrémités ouvertes sont visibles, sans obligation de fermer un circuit. | M |
| F-006 | Placement rapide d'une série de pièces compatibles ; duplication et sélection multiple. | V1 |
| F-007 | Variantes : droites de plusieurs longueurs, courbes de différents rayons, double aiguillage, voies parallèles. | V1 |
| F-008 | Ponts, rampes, tunnels et croisements dénivelés, avec connexions compatibles en hauteur. | V1 |
| F-009 | Terrain extensible par zones, herbe, sable, neige, chemins, routes, eau ; pinceau simple. | V1 |
| F-010 | Relief et édition avancée du terrain. | E |

Le catalogue doit être visuel : miniature 3D ou pictogramme, catégories Rails / Trains / Décors / Lumières. Les pièces ne coûtent rien. Une pose invalide est refusée avec un retour visuel et, si nécessaire, un message localisé. La construction ne requiert pas de connaître la signalisation ferroviaire réelle.

### 2.2 Trains et circulation

| ID | Besoin | Priorité |
|---|---|---|
| F-020 | Poser une locomotive sur une voie, la retirer et choisir sa couleur. | M |
| F-021 | Démarrer, arrêter, régler la vitesse, reculer, allumer/éteindre les phares et actionner un sifflet. | M |
| F-022 | Déplacement continu avec accélération/freinage doux et orientation suivant les courbes. | M |
| F-023 | Cliquer ou toucher directement un aiguillage pour changer sa direction ; animation synchronisée des lames, de la tringlerie et du levier, état actif visible et petit son de fin de bascule ; refus si occupé/réservé ou déjà en transition. | M |
| F-024 | Arrêt sûr devant un butoir, une extrémité non raccordée ou une voie bloquée ; pas de déraillement punitif. | M |
| F-025 | Composer une rame : locomotives, wagons voyageurs, marchandises et cadeaux ; attelage visuel cohérent. | V1 |
| F-026 | Plusieurs trains indépendants, choix du train actif, commandes individuelles ou pause globale. | V1 |
| F-027 | Prévenir les collisions et réserver les portions conflictuelles ; signalisation rouge/verte facultative. | V1 |
| F-028 | Gares avec arrêt automatique et durée réglable ; passages à niveau animés ; cloches. | V1 |
| F-029 | Automatisation simple : itinéraires enregistrés, changement d'aiguillage et arrêt en gare. | E |
| F-030 | Variantes de locomotives (vapeur, diesel, électrique, express de Noël) avec sons et effets associés. | V1 |

En mode construction, la simulation peut être mise en pause. Un rail occupé ou réservé ne peut pas être déplacé ni supprimé sans retrait explicite de la rame concernée. Un aiguillage occupé ou réservé ne peut pas être basculé ; le joueur reçoit un retour clair. Le mode normal ne nécessite ni horaires ni gestion de trafic complexe.

### 2.3 Caméra et commandes

| ID | Besoin | Priorité |
|---|---|---|
| F-040 | Caméra 3D orthographique par défaut, vue dominante du dessus légèrement inclinée, nord réinitialisable. | M |
| F-041 | Déplacement libre horizontal sur le plateau à la souris ; zoom progressif centré sur le pointeur ; déplacement au clavier. | M |
| F-042 | Rotation orbitale autour d'un point focal, inclinaison limitée, retour à la vue verticale et recentrage. | M |
| F-043 | Contrôles tactiles équivalents : glisser, pincement, rotation à deux doigts ; boutons explicites pour les actions d'édition. | M |
| F-044 | Mode contemplation sans interface ; suivi fluide d'un train sélectionné. | V1 |
| F-045 | Caméra cinématique, promenade à hauteur de jouet ou embarquée à bord d'un train. | E |

Commandes initiales proposées, modifiables ultérieurement : clic gauche = sélectionner/poser ; bouton milieu maintenu = déplacer la caméra ; bouton droit maintenu = orbiter ; molette = zoom ; R = tourner la pièce ; Suppr = supprimer ; Ctrl+Z/Ctrl+Y = annuler/rétablir ; Espace = pause/reprise ; Échap = annuler/quitter l'outil ; WASD/ZQSD et flèches = déplacer la caméra selon disposition. Aucun raccourci n'est indispensable sur Android. L'UI capture les événements avant le monde 3D. Sur mobile, en mode édition, le toucher pose/sélectionne et le glissement à deux doigts navigue ; en mode navigation, un doigt déplace la caméra. Un geste ne déclenche jamais une pose involontaire.

### 2.4 Décors et direction artistique

| ID | Besoin | Priorité |
|---|---|---|
| F-050 | Rendu 3D low poly toy-like : formes arrondies, couleurs douces, matériaux plastiques mats/satinés, ombres de contact. | M |
| F-051 | Décors plaçables et orientables : arbres, sapins, maisons, petite gare, rochers, clôtures, bancs, lampadaires. | M |
| F-052 | Guirlandes lumineuses, cadeaux, bonhommes de neige, couronnes, étoiles, toits enneigés et train de Noël. | V1 |
| F-053 | Guirlandes sur bâtiments, sapins et éléments dédiés ; couleurs, intensité, mode fixe ou scintillement lent. | V1 |
| F-054 | Villages, routes, ponts décoratifs, plans d'eau et variantes saisonnières. | V1 |
| F-055 | Catalogue extensible sans modification du code pour les nouveaux modèles statiques. | V1 |
| F-056 | Effets juicy : emboîtement avec petit rebond, surbrillance, son doux ; roues, fumée, leviers et animations décoratives. | M/V1 |

Le monde doit ressembler à un diorama et non à une carte technique. Pas de contours agressifs, d'effets stroboscopiques ou d'interface encombrante. Les animations d'édition n'affectent pas les positions logiques. La caméra peut tourner : les modèles doivent être cohérents sous tous les angles autorisés. Les visuels, sons, polices et modèles doivent avoir une licence compatible avec leur redistribution ; pas de reproduction de logos ou pièces de marque.

### 2.5 Ambiance et son

| ID | Besoin | Priorité |
|---|---|---|
| F-060 | Choix manuel de l'heure et cycle jour/nuit progressif avec vitesse réglable, pause et crépuscule. | M |
| F-061 | Éclairage solaire directionnel, lumière ambiante colorée, fenêtres, lampadaires, phares et guirlandes nocturnes. | M/V1 |
| F-062 | Halos doux, bloom modéré, ombres, réglage de la luminosité et mode zen. | V1 |
| F-063 | Météo sélectionnable : clair, pluie, neige, brouillard ; transitions douces, intensité réglable. | M/V1 |
| F-064 | Flaques/reflets simplifiés, neige visuelle sur le terrain et certains objets, arbres animés par un vent léger. | V1 |
| F-065 | Sons du train, roues, aiguillages, pose de pièces, pluie, vent, musique douce facultative ; volumes séparés. | M/V1 |
| F-066 | Réglage permettant de réduire les animations, particules, scintillements et effets lumineux. | M/V1 |

La météo est essentiellement cosmétique et ne perturbe pas la conduite. Les réglages de temps, météo et éclairage sont indépendants de la vitesse des trains. En mode zen, l'interface peut se masquer, les trains continuent à rouler et la caméra reste contrôlable.

### 2.6 Interface, sauvegarde et langues

| ID | Besoin | Priorité |
|---|---|---|
| F-070 | Menu principal, barre d'outils, palette de pièces, panneau de train, commandes ambiance, paramètres et aide contextuelle. | M |
| F-071 | UI responsive, redimensionnable, lisible sur écran haute densité et tactile ; pas de dépendance à un clavier. | M |
| F-072 | Sauvegarde manuelle et automatique locale ; plusieurs mondes nommés, réouverture, sauvegarde de la caméra et de l'ambiance. | M |
| F-073 | Export/import de mondes en fichier portable entre les quatre plateformes ; validation et protection contre les fichiers invalides. | V1 |
| F-074 | Français et anglais, choix initial selon langue du système si disponible, changement à chaud et mémorisation. | M |
| F-075 | Architecture extensible à d'autres langues : texte Unicode, chaînes externalisées, noms/descriptions de pièces localisés. | M |
| F-076 | Capture d'écran sans UI, partage de créations par fichier ; exemples de circuits et tutoriel court. | V1 |
| F-077 | Thèmes de décor et défis purement facultatifs (boucle, deux trains, village de Noël). | E |

## 3. Exigences non fonctionnelles

- Objectif de code commun : 95 % ou plus du code applicatif C++ (hors dépendances, scripts de build, lanceurs et manifestes). Toute exception doit être justifiée dans une décision d'architecture. Aucun fork du gameplay par plateforme.
- Simulation testable sans fenêtre et sans GPU ; pas de dépendance de la logique métier à Raylib, au système de fichiers ou à la fréquence de rendu.
- Cible initiale de 60 images/s sur PC et mobiles compatibles ; profil réduit permettant 30 images/s stables sur appareil modeste. Ces objectifs sont à mesurer, pas des performances garanties.
- Pas de temps fixe pour la simulation (60 Hz initial) ; interpolation visuelle, delta borné et nombre maximal de rattrapages ; pas de simulation de plusieurs heures après suspension.
- Réactivité : apparition du retour de pose au prochain frame dans des conditions normales. Zoom et caméra continus, sans saut.
- Monde alloué à la demande par zones ; pas de dimension fixe inscrite dans le format. Des limites de sécurité et budgets de ressources restent indispensables.
- Sauvegarde résistante aux interruptions, version de format, validation stricte, messages d'erreur localisés, récupération de la dernière sauvegarde valide.
- Aucun accès réseau requis pour jouer nativement. Sur Web, premier chargement servi en HTTP(S), jeu local ensuite ; cache hors ligne persistant (PWA) prévu en V1.
- Accessibilité : UI adaptable, contrastes suffisants, pas d'information uniquement codée par couleur, réduction des effets et sons réglables.
- Mesure des performances avec scènes reproductibles et appareils/navigateurs de référence définis en phase 0. Objectif de référence initial : 1 000 pièces de rail, 2 000 décors, 10 trains de 5 véhicules ; ajustable après mesure, sans imposer cette taille au joueur.
- Sécurité : aucune exécution de script issu d'une sauvegarde, limites de taille et de nombre d'objets à l'import, dépendances épinglées, aucun secret de signature dans le dépôt.

## 4. Stack technique préconisée

| Domaine | Choix |
|---|---|
| Langage | C++23 portable au départ ; C++26 comme cible, activation de ses fonctionnalités uniquement si disponibles sur les quatre toolchains. Pas de dépendance aux extensions d'un compilateur. |
| Bibliothèque multimédia et 3D | Raylib 6.0 (C API), enveloppée dans des classes C++ RAII là où la gestion de ressources le nécessite. |
| Rendu | OpenGL 3.3 desktop ; OpenGL ES 3.0 Android ; WebGL 2 via Emscripten. |
| Shaders | GLSL 330 et GLSL ES 300, sources communes et préambules spécifiques. |
| UI | UI légère maison au-dessus des primitives Raylib, widgets partagés, layout responsive, capture des entrées, atlas de glyphes. |
| Mathématiques | Types métier indépendants, raymath côté rendu si nécessaire ; pas de moteur physique généraliste. |
| Audio | Raylib/miniaudio, OGG et WAV, mixage par catégories. |
| Modèles 3D | Blender ; export glTF 2.0 / GLB ; textures PNG, atlas et palettes ; unités, pivot et orientation normalisés. |
| Données | JSON UTF-8, nlohmann/json ; schémas documentés pour sauvegardes, catalogue et traductions. |
| Traductions | Catalogues JSON par locale, IDs stables ; formatage nommé, règles de pluriel et fallback. Police libre de type Noto Sans. |
| Build | CMake, CMakePresets.json, Ninja ; dépendances et toolchains versionnées ; FetchContent ou équivalent épinglé. |
| Tests | Catch2 v3 + CTest, tests sans rendu, tests d'intégration et smoke tests graphiques. |
| Qualité | clang-format, clang-tidy, warnings, ASan/UBSan sur plateformes compatibles. |
| Contrôles locaux | CMake/CTest, contrôleur documentaire Tree-sitter C++ et matrice locale Windows/Linux/Android/Web ; aucun GitHub Actions. |
| Web | Emscripten SDK épinglé, HTML minimal, JavaScript limité au démarrage, persistance, téléchargement/import et intégration navigateur. |
| Android | NDK Clang, SDK, Gradle/AGP, Activity compatible Raylib et petit pont JNI uniquement si requis. APK ARM64 ; AAB pour une éventuelle distribution Play Store. |

Raylib est préférable ici à la création d'un backend graphique complet au-dessus de SDL3 : son API couvre les primitives 3D, caméras, modèles, shaders, entrées et audio. Le projet reste néanmoins propriétaire de sa logique ferroviaire et de son rendu de haut niveau. Raylib ne fournit pas un moteur complet d'ombres, de bloom, de scène ou d'UI avancée : ces fonctions devront être conçues et testées.

Les variantes C++26 et les backends ES3/WebGL2 doivent être validés en phase 0. Le nouveau backend Web de Raylib 6.0 est un risque de compatibilité ; une version stable alternative ou un backend de repli Raylib peut être retenu après le spike. Ne pas développer deux moteurs parallèles. Si une fonctionnalité graphique n'est pas portable, définir une dégradation visuelle plutôt que dupliquer le jeu.

Références techniques (consultées pour le cadrage) :
- https://github.com/raysan5/raylib/releases
- https://github.com/raysan5/raylib/wiki/raylib-platforms-and-graphics
- https://github.com/raysan5/raylib/blob/master/examples/Makefile
- https://en.cppreference.com/w/cpp/compiler_support
- https://emscripten.org/docs/
- https://developer.android.com/ndk
- https://cmake.org/cmake/help/latest/
- https://www.khronos.org/gltf/

## 5. Architecture logicielle

### 5.1 Modules et dépendances

```mermaid
flowchart TD
    Entry[Entrées et cycle de vie des plateformes] --> App[Application et commandes]
    App --> Editor[Éditeur et UI]
    App --> Sim[Simulation ferroviaire]
    App --> World[Monde et ambiance]
    App --> Save[Persistance]
    Editor --> Sim
    Editor --> World
    Sim --> Core[Core C++ indépendant]
    World --> Core
    Save --> Core
    App --> Render[Rendu 3D et audio]
    Render --> Raylib[Raylib]
    Entry --> Platform[Services plateforme]
    Save --> Platform
    Editor --> I18N[Localisation]
```

- Core : identifiants stables, types, mathématiques de base, temps, résultats/erreurs, journalisation, événements simples.
- Railway : catalogue de voies, connexions, géométrie, graphe, validation, occupation et aiguillages.
- Simulation : locomotives, véhicules, commandes, vitesse, trajectoires, attelage, réservations, horloge fixe.
- World : grille et zones, objets décoratifs, terrain, heure, météo, état du monde.
- Editor : outils, sélection, placement, commandes réversibles, aperçu et historique.
- Rendering : modèles, matériaux, caméra, picking, éclairage, effets, culling, rendu UI.
- Audio : ressources, volumes, événements sonores, boucles et ambiance.
- I18n : catalogues, formatage, langue courante et atlas de caractères.
- Persistence : DTO, sérialisation, validation, migrations et récupération.
- Platform : entrée, cycle de vie, répertoires, stockage asynchrone, import/export ; interfaces minimales avec implémentations natives et Web.
- App : composition des modules, écrans, boucle de frame, traduction des entrées en commandes. Seul point d'orchestration.

Pas d'ECS généraliste, de scripting, de moteur physique ni de réseau dans le MVP. Utiliser des structures simples, collections contiguës, identifiants typés et composition. Le rendu lit un état logique ; il ne le modifie jamais directement.

### 5.2 Modèle ferroviaire

Repère : X/Z au sol, Y en hauteur, unités communes à tous les modèles. Grille de 1 unité et zones de 16×16 pour le terrain et l'index spatial ; les voies peuvent être positionnées hors grille par raccord magnétique à un port. Altitude discrète initiale pour les voies surélevées. Une pièce peut traverser plusieurs cellules/zones. Les coordonnées logiques et tangentes des ports sont indépendantes des maillages ; calcul des poses en double précision, quantification de stockage et tolérance de raccord explicite, à valider en P2.02 avant généralisation. La grille ne contraint plus les extrémités des rails à des milieux de bords.

Une définition de pièce comporte : identifiant de type stable, famille et clés de traduction, paramètres géométriques (longueur, rayon, angle et entraxe selon la famille), modèle GLB, empreinte géométrique et index spatial, ports (position locale, tangente sortante, niveau, écartement), routes internes, états d'aiguillage et pièces mobiles nommées. Une instance comporte un ID, une pose logique et un état. Un port se raccorde à au plus un autre port compatible ; positions coïncidentes dans la tolérance documentée, tangentes opposées, même écartement et altitude requises. Distinguer raccord explicite du graphe et proximité spatiale ; aucune connexion involontaire.

Le graphe est constitué de ports et de trajectoires internes, complété par les raccords entre pièces. Un croisement contient deux trajectoires sans connexion entre elles, mais partage une zone de conflit à niveau. Un aiguillage simple possède trois ports et sélectionne une route autorisée ; les pièces complexes peuvent avoir davantage de ports et d'états. Les transitions interdites sont explicitement rejetées. Le graphe distingue les états stables et la transition : aucune route traversant le mécanisme mobile n'est ouverte pendant une bascule. Les voies surélevées ne partagent pas les zones de conflit au sol.

Trajectoires : droites et arcs circulaires lorsque possible, courbes paramétriques pour les aiguillages et rampes. Table de longueur d'arc précalculée pour avancer en distance physique et non en paramètre brut ; tangentes utilisées pour la rotation des véhicules. Les ports doivent assurer au minimum une continuité de position et de tangente.

**Aiguillages animés — contrat commun obligatoire dès le MVP (décision du propriétaire du 1er décembre 2026).**

- Modèle : corps fixe (rails extérieurs, cœur, contre-rails, traverses et supports), deux lames effilées mobiles, tringle et levier en nœuds distincts. Pivots locaux, axes, course de déplacement et poses de chaque état définis dans le catalogue. Le mécanisme doit paraître solidaire : la lame fermée rejoint le rail fixe, l'autre laisse le passage libre. Une lame peut fléchir de manière stylisée ou pivoter avec une géométrie adaptée ; ne pas déplacer rigidement les rails extérieurs. Le cœur fixe conserve uniquement les lacunes fonctionnelles nécessaires aux boudins de roues ; aucun trou béant, rail interrompu sans justification ni traverse manquante. Les deux itinéraires et les volumes balayés par roues/boudins seront contrôlés. Les ports restent immobiles.
- Logique : pour un aiguillage simple, état stable Straight/Diverging, cible explicite et phase Stable/Switching ; progression sur pas fixe, durée initiale de 0,25 s (15 ticks à 60 Hz), ajustable par définition et indépendante du framerate. Interpolation visuelle douce entre poses des nœuds ; aucune mutation du graphe par le renderer. Dès acceptation de la commande, verrouiller l'entrée sur les routes concernées. À la fin du dernier tick, publier atomiquement le nouvel état stable et rouvrir uniquement sa route. Un croisement sans mécanisme mobile n'est pas animé artificiellement.
- Sécurité : refuser une demande si l'aiguillage est occupé, réservé, si un véhicule est déjà engagé dans une zone d'approche ne permettant pas de s'arrêter, ou si une transition est en cours ; aucun basculement automatique sous un train. La simulation doit empêcher toute nouvelle entrée pendant la transition, avec freinage/arrêt sûr en amont et indication localisée. La même contrainte s'applique à la suppression, au déplacement et à la rotation de la pièce. En cas de pause, la progression suit l'horloge de simulation ; reprise sans saut. Une demande vers l'état déjà actif est sans effet. Les mécanismes multiples de P6.08 étendent cette machine d'états sans permettre des itinéraires incompatibles.
- Présentation : animer les deux lames, la tringle et le levier de façon synchronisée, avec retour visuel du refus et petit clac de verrouillage en fin de transition, désactivable par les réglages audio. Indicateur supplémentaire non uniquement colorimétrique ; lanterne et enrichissements décoratifs en P5/P6. Le clic/toucher doit fonctionner sur la pièce dans le monde, sans conflit avec la pose ou la caméra.
- Persistance : sauvegarder état stable, cible éventuelle et progression logique de la transition (ticks entiers), reconstruire la pose visuelle et le verrouillage à la lecture. Ne jamais sérialiser les matrices GPU ou handles. Valider que les états et routes existent dans le catalogue ; interdire les combinaisons incohérentes avec l'occupation. Les tests de sauvegarde en cours de bascule relèvent de P4.02.


État du train : ID, trajet courant, distance parcourue, sens, vitesse, consigne, accélération/freinage, véhicules et historique de trajet. L'historique permet aux wagons de suivre réellement la route empruntée par la locomotive, même aux bifurcations. La marche arrière tient compte de l'extrémité active de la rame. Pas de téléportation de wagons au changement de voie.

En V1, réservation de zones occupées et de zones d'arrêt anticipées ; distance de freinage et priorité déterministe. Une réservation couvre la rame entière jusqu'au dégagement. Les changements d'aiguillage sont interdits sous occupation/réservation. En cas d'interblocage, arrêt sûr et indication au joueur ; pas de promesse de résolution automatique universelle.

### 5.3 Boucle de jeu

```text
init() -> charger les paramètres, traductions, ressources et monde
frame(dt):
    collecter les entrées normalisées et gérer la priorité UI
    construire et appliquer les commandes de jeu/éditeur
    accumuler un dt borné
    exécuter les pas fixes de simulation dans une limite de rattrapage
    mettre à jour caméra, ambiance et animations visuelles
    dessiner la scène 3D interpolée puis l'UI
    traiter les événements audio et opérations de stockage
shutdown() -> sauvegarder selon les capacités de la plateforme et libérer
```

Le navigateur appelle frame via la boucle Emscripten/Raylib non bloquante ; Android gère pause/reprise, perte/recréation éventuelle du contexte et back. Les sauvegardes ne dépendent pas exclusivement de shutdown. Les ressources GPU sont recréables depuis les données d'origine.

### 5.4 Rendu 3D et ambiance

Caméra orthographique avec projection configurable, cible sur le plateau, yaw/pitch et zoom lissés. Picking par rayon caméra vers plan du sol puis objets/voies ; pour les ponts, sélectionner une surface/altitude explicite. La logique de caméra et les gestes sont communs ; seuls les événements bruts sont adaptés.

Pipeline initial : terrain opaque → rails et décors opaques → trains → ombres/lumière → transparences et particules → post-traitement facultatif → UI. L'ordre exact peut évoluer avec les besoins de profondeur ; transparences triées et sans écritures de profondeur inappropriées.

Lumière directionnelle + ambiante ; matériaux simples et palette cohérente. Ombres de contact projetées ou précalculées dans le profil bas ; shadow map directionnelle dans le profil haut après validation. Fenêtres et guirlandes émissives, halos locaux, phares simples ; pas d'ombre dynamique pour chaque ampoule. Bloom optionnel en résolution réduite. Pluie/neige/fumée via particules bornées et recyclées, brouillard via shader, neige par variation de matériau. Aucun calcul météo physique.

Optimisations après mesure : modèles/maillages partagés, instancing si validé sur les quatre cibles, regroupement par matériau, culling par zone, distance d'affichage, niveaux de détail si nécessaires, atlas de textures. Budgets de particules, ombres, résolution interne et post-traitement configurables. Ne pas introduire prématurément de multithreading GPU ou de renderer Vulkan spécifique.

#### Portabilité des API graphiques

Le rendu initial utilise Raylib/OpenGL 3.3, OpenGL ES 3.0 et WebGL 2. Vulkan, DirectX et WebGPU ne sont pas des exigences du MVP. Prévoir une frontière légère IRenderer (caméra, soumission de scène, ressources par identifiants, matériaux, effets et UI) avec RaylibRenderer comme seule implémentation initiale. Les types et handles Raylib ne doivent pas traverser cette frontière vers la simulation et l'éditeur. Ne pas reproduire une API GPU générique complète. En cas de limitation mesurée, évaluer SDL GPU, Dawn ou Diligent Engine et leur compatibilité effective sur les quatre cibles, avant tout second backend. La migration des shaders et des ressources reste un coût réel.

#### Production interne des modèles 3D

Les modèles de TinyTracks sont originaux et produits dans le cadre du développement, par les agents de codage ; ne pas reporter leur création sur le propriétaire du projet ni imposer l'achat de packs. Utiliser Blender en mode headless avec scripts Python bpy reproductibles pour les modèles complexes, et des générateurs géométriques déterministes pour les rails, éléments modulaires et variantes. Conserver les scripts, sources et paramètres dans art/ ; exporter les GLB dans assets/models/ avec catalogue, matériaux, unités et pivots normalisés. Blender est un outil de production sur machine hôte, pas une dépendance d'exécution. Pour les rails, dériver les ports, trajectoires et maillages d'une définition commune afin d'éviter les raccords visuels incohérents. Vérifier automatiquement les dimensions, pivots, ports, budget de triangles et présence des fichiers ; produire des rendus de contrôle sous plusieurs angles, puis valider visuellement les silhouettes, raccords et éclairage dans le moteur. Utiliser des primitives temporaires seulement pour les preuves techniques. Aucune image de référence n'est un modèle 3D exploitable. Les assets externes éventuels exigent une licence vérifiée et une décision explicite.

### 5.5 Multilingue dès le socle

- Catalogues UTF-8 : assets/i18n/en.json (référence), fr.json ; locale BCP 47, choix système → langue de base → anglais.
- Chaque texte visible passe par une clé stable, par exemple ui.train.speed, rail.switch_left.name ou error.save.invalid. Pas de phrases affichées directement dans le C++.
- Formatage via arguments nommés, jamais de concaténation de morceaux de phrases. Pluriels par locale ; première implémentation en/fr testée et extensible. Les traductions contiennent la même liste de paramètres que la référence.
- Résolution de langue à chaud, réévaluation des layouts, dimensions calculées d'après le texte ; police et atlas de glyphes Unicode adaptés.
- Noms de types internes, IDs, chemins et schémas de sauvegarde indépendants de la langue. Les noms personnalisés par le joueur ne sont pas traduits.
- Vérification locale automatique des clés manquantes, doublons, paramètres incompatibles et JSON invalide ; pseudo-locale pour détecter les textes coupés et non traduits.
- Tester accents, apostrophes, texte plus long et changement de langue en jeu. Préparer l'interface pour d'autres langues ; le support RTL et les écritures nécessitant shaping ne sont pas promis pour le MVP, une intégration HarfBuzz/équivalent sera étudiée avant leur ajout.
- Les erreurs techniques ont un code stable et un détail de diagnostic séparé ; les messages utilisateur sont localisés.

### 5.6 Persistance et données

Format JSON commun : format_version, metadata, world (seed, zones, terrain, instances de voies et décors), trains (état, composition et historique de circulation nécessaire), ambiance (heure/météo), caméra. Paramètres globaux (langue, audio, qualité, commandes) séparés du monde. Aucun handle GPU ni pointeur sérialisé. Catalogue d'assets avec IDs stables, chemins, empreintes et données spécifiques. Reconstituer le graphe depuis les pièces, et vérifier les références à la lecture.

Native : stockage dans le dossier utilisateur de la plateforme ; écriture temporaire, validation, remplacement atomique si disponible et sauvegarde précédente. Web : système de fichiers Emscripten/IDBFS synchronisé avec IndexedDB ; chargement initial asynchrone et confirmation de sauvegarde seulement après réussite de la synchronisation. Gérer quota, indisponibilité, navigation privée et export de secours. Android : stockage privé de l'application et document picker pour import/export ; pas d'accès global obligatoire.

Sauvegardes automatiques temporisées et aux étapes importantes, sérialisation hors mutation de l'état. Import transactionnel : vérifier version, taille, IDs, coordonnées, géométrie, références et valeurs numériques avant de remplacer le monde courant. Tests de round-trip, corruption, interruption et migrations. Pendant le développement, documenter les incompatibilités ; à partir de la première version publique, préserver la lecture des sauvegardes précédentes ou fournir une migration explicite.

### 5.7 Arborescence proposée

```text
tinytracks/
  README.md
  PLAN_DE_REALISATION.md
  CMakeLists.txt
  CMakePresets.json
  cmake/
  src/
    core/
    app/
    railway/
    simulation/
    world/
    editor/
    rendering/
    audio/
    ui/
    i18n/
    persistence/
    platform/
      common/
      desktop/
      android/
      web/
  assets/
    models/
    textures/
    shaders/
    audio/
    fonts/
    i18n/
    catalogs/
    examples/
  art/                   # sources Blender et conventions
  platforms/
    android/
    web/
  tests/
    unit/
    integration/
    fixtures/
  tools/
  docs/
    decisions/
    TESTS.md
    BUILD.md
  AGENTS.md              # règles impératives et vérification locale
```

Cibles CMake proposées : tinytracks_core (métier), tinytracks_app (orchestration et interface), tinytracks_render (Raylib), tinytracks (exécutable/entrée) et tinytracks_tests. Les dépendances sont orientées vers le core ; les tests peuvent compiler le core sans Raylib.

### 5.8 Plateformes et compilation

| Cible | Chaîne | Livrable | Particularités |
|---|---|---|---|
| Windows x64 | MSVC récent, Ninja | EXE + ressources / archive ZIP | DPI, redimensionnement, stockage utilisateur |
| Linux x64 | GCC ou Clang récent, Ninja | archive native, AppImage en V1 | X11/Wayland selon backend validé |
| Android ARM64 | Clang NDK, CMake, Gradle | APK, AAB en V1 | tactile, orientation paysage initiale, reprise, stockage privé |
| Web wasm32 | Emscripten/Clang, CMake | HTML + JS + WASM + ressources | WebGL2, boucle navigateur, audio au geste, IndexedDB |

Tous les outils et dépendances sont épinglés après les tests de phase 0. Les scripts spécifiques ne contiennent pas de gameplay. Compiler localement les quatre cibles selon la disponibilité des SDK avant validation d'un jalon, tests métier natifs systématiques ; tests de navigateur avec Playwright si faisable, appareils Android réels pour les validations graphiques et tactiles. Les profils de build debug/release et les commandes de lancement sont documentés.

## 6. Règles de réalisation

Le fichier [AGENTS.md](AGENTS.md) est le référentiel normatif des conventions et des en-têtes documentaires. Le contrôleur local obligatoire et ses auto-tests sont intégrés au build CMake et à CTest dès l'amorçage. Aucun workflow GitHub Actions ne doit être créé. Les tests doivent être réellement exécutés avant de déclarer une tâche validée.

- Langage des documents, commentaires et en-têtes : français ; identifiants de code en anglais cohérents avec les API. UTF-8 et fins de lignes normalisées.
- Chaque fichier de code possède un en-tête : rôle, responsabilité et informations utiles. Chaque classe, structure, énumération, fonction et méthode déclarée est documentée : objectif, paramètres, retour (y compris absence de retour si pertinent), erreurs et invariants utiles. Ne pas inventer d'auteur/date ni répéter du commentaire sans valeur.
- RAII, ownership explicite, pas de new/delete manuels dans le code applicatif ; const-correctness, std::span, types forts lorsque pertinents. Pas de singleton global mutable, de macro métier ou de duplication de logique.
- Les fonctions métier pures sont privilégiées ; tests avant correction d'un bug ; comportement des erreurs explicite. Une décision technique significative est documentée dans docs/decisions.
- Backlog en Markdown, pas d'obligation de créer des issues. Une tâche = un changement cohérent, revue, tests, documentation et mise à jour des cases. Commits de portée limitée, pas de mélange entre fonctionnalité et refactorisation massive.
- Definition of Done (DoD) : critères de tâche satisfaits, build des quatre cibles validé localement au jalon (état des cibles non disponibles explicitement consigné), tests concernés verts, aucun warning nouveau dans notre code, régression vérifiée, textes localisés, ressources/licences référencées, état de recette documenté. Une compilation seule ne prouve pas une recette graphique ou tactile.
- Jalons : P0 socle prouvé ; P1 fenêtre portable ; P2 circuit éditable ; P3 premier train ; P4 MVP localisé et sauvegardable ; P5 univers toy-like complet ; P6 V1 jouable ; P7 V1 distribuable. Les tâches E restent optionnelles.

## 7. Plan de réalisation détaillé

Lecture : chaque phase dépend des jalons précédents sauf indication. Les tâches sont atomiques à l'échelle d'un commit ou petit lot. La colonne implicite « validation » après la flèche décrit le résultat attendu ; aucun chiffrage de durée n'est fixé avant les prototypes.

### Phase 0 — Cadrage et preuves techniques (bloquante)

- [x] P0.01 — Valider ce document, le périmètre MVP et les exclusions → vision et arbitrages approuvés (voir § 1.1, 1er décembre 2026).
- [x] P0.02 — Définir les conventions de code, de données, de commits et la licence du dépôt (décision propriétaire) → AGENTS.md et décision de licence (1er décembre 2026).
  - [x] Conventions complémentaires de code, de données, de ressources et de commits : [AGENTS.md](AGENTS.md).
  - [x] Licence et conséquences documentées dans [LICENSE](LICENSE).
  - [x] Décision du propriétaire : code accessible et modifiable sans exploitation commerciale ; [PolyForm Noncommercial 1.0.0 et périmètre](LICENSE).
  - Recette documentaire : cohérence avec AGENTS.md et le plan vérifiée. Le contrôleur local n'a pas été exécuté : les modules Tree-sitter requis sont absents de l'environnement de travail et leur installation n'a pas abouti. Aucun changement de code applicatif ni de contrôleur pour cette tâche. P0.02 validée sur ses livrables documentaires après vérification des fichiers distants ; P0.03 reste à réaliser séparément.
- [x] P0.03 — Tester C++23 et les fonctionnalités C++26 souhaitées sur les quatre compilateurs → matrice des résultats et versions retenues.

  - [x] Sonde reproductible : [tools/probe_cpp.py](tools/probe_cpp.py), Python standard, sans GitHub Actions et sans dépendance au moteur.
  - [x] Linux x86_64 : compilation, liaison et exécution des sondes avec GCC 14.2.0 et Clang 17.0.0 (bibliothèque standard disponible sur l'hôte).
  - [x] Windows x64 : MSVC et sa bibliothèque standard ont compilé, lié et exécuté les deux sondes C++23.
  - [x] Android ARM64 : Clang NDK et libc++ ont compilé et lié les sondes pour l'API 24. Les binaires AArch64 ont été exécutés sous Android API 37 dans l'émulateur x86_64 via `libndk_translation.so`.
  - [x] WebAssembly : Emscripten et libc++ ont produit des binaires wasm32 exécutés sous Node.js.
  - [x] Les versions de référence et le choix du standard sont consignés dans la [décision P0.03](docs/decisions/p0_03_toolchains_cpp.md).

  **Matrice de recette P0.03 — résultats réellement obtenus le 1er décembre 2026**

  | Cible / outil | C++23 : mode et bibliothèque | Mode C++26 expérimental | static_assert avec expression | Indexation des packs | État |
  |---|---|---|---|---|---|
  | Linux x86_64, GCC 14.2.0 et libstdc++ | 2/2, exécutés | 3/4, exécutés | OK | Échec compilation | C++23 validé |
  | Linux x86_64, Clang 17.0.0 (recette précédente) | 2/2, exécutés | 4/4, exécutés | OK | OK | Résultat complémentaire |
  | Windows x64, MSVC 19.44.35228 et SDK 10.0.26100.0 | 2/2, exécutés | 2/4, exécutés | Échec compilation | Échec compilation | C++23 validé |
  | Android ARM64, NDK 30.0.16248370, Clang 21.0.0 et libc++ | 2/2, exécutés | 4/4, exécutés | OK | OK | C++23 validé sur émulateur via traduction ARM64 |
  | Web wasm32, Emscripten 7.0.0 et libc++ | 2/2, exécutés | 4/4, exécutés | OK | OK | C++23 validé sous Node.js 24.19.0 |

  La sonde de bibliothèque compile et vérifie `std::expected`, `std::span`, `std::views::zip` et `std::to_underlying`. Les chaînes retenues déclarent `__cplusplus` à 202302 en C++23 et 202400 en mode expérimental. Les totaux C++26 incluent deux sondes du socle réexécutées dans le mode expérimental et les deux fonctionnalités ciblées. Le code de sortie de la sonde dépend du socle C++23. Le résultat C++26 décrit uniquement les fonctionnalités testées.

  **Reproduction locale**

  ```sh
  # Linux : GCC 14.2.0 vérifié dans un environnement Ubuntu 24.04 x86_64 sous WSL2
  python3 tools/probe_cpp.py --compiler g++-14
  # Recette complémentaire précédente, avec Clang 17.0.0
  python tools/probe_cpp.py --compiler clang++
  # Windows x64 : depuis le terminal développeur Visual Studio x64
  python tools/probe_cpp.py --compiler cl --style msvc
  # Web : activer emsdk 7.0.0 dans le terminal, puis utiliser le Node du SDK
  python tools/probe_cpp.py --compiler em++ --output-suffix .js --runner node
  ```

  Android depuis PowerShell, après sélection de la cible avec `adb devices`. La liaison statique de libc++ permet de transférer uniquement l'exécutable avec le [lanceur ADB](tools/run_android_probe.py).

  ```powershell
  $sdk = "$env:LOCALAPPDATA\Android\Sdk"
  $ndkBin = "$sdk\ndk\30.0.16248370\toolchains\llvm\prebuilt\windows-x86_64\bin"
  python tools/probe_cpp.py --compiler "$ndkBin\clang++.exe" --arg=--target=aarch64-linux-android24 --arg=-static-libstdc++ --output-suffix '' --runner python --runner tools/run_android_probe.py --runner=--adb --runner "$sdk\platform-tools\adb.exe" --runner=--serial --runner emulator-5554
  ```

  Contrôles sur Windows : installation des dépendances Python épinglées, analyse documentaire (1 source C++, 0 violation), 10 auto-tests, configuration et build CMake du socle avec Visual Studio et Ninja, puis CTest en Debug (2/2 avec chaque générateur). Le lanceur ADB restitue également le code d'échec 7 d'un binaire de contrôle et retire sa copie distante.

  La recette Android sur matériel ARM64 et l'exécution sur un système à l'API minimale restent à vérifier. La recette graphique et tactile sur appareil réel relève de P0.05, et la recette navigateur de P0.06.

  Le commit de recette `bb7e233` a été vérifié sur `origin/main` avant la clôture de P0.03. La recette a été exécutée localement, sans GitHub Actions.
- [x] P0.04 — Compiler Raylib 6.0 sur Windows et Linux → fenêtre et cube 3D sur les deux.

  La [scène minimale](tests/probes/scene_probe.cpp) dessine un plateau, un rail et un cube-locomotive en projection orthographique. Le test ouvre une fenêtre de 640 × 480 et vérifie la présence du cube en relisant le pixel central. Le binaire peut aussi être lancé en mode interactif, sans l'option `--verify`.

  Raylib 6.0 a été compilée depuis le commit `dbc56a87da87d973a9c5baa4e7438a9d20121d28` ([sources et licence zlib/libpng](https://github.com/raysan5/raylib/tree/dbc56a87da87d973a9c5baa4e7438a9d20121d28)), en statique avec GLFW et OpenGL 3.3. TinyTracks relie WinMM sous Windows, car le paquet CMake statique de cette version n'exporte pas cette dépendance.

  | Cible | Recette locale |
  |---|---|
  | Windows x64 | MSVC 19.44.35228, GLFW/Win32, Intel HD Graphics 630 et OpenGL 3.3. Centre RGB (0, 121, 241), CTest 3/3. |
  | Linux x86_64 | GCC 14.2.0 sous Ubuntu 24.04/WSL2, GLFW/X11 via Xvfb et Mesa llvmpipe 25.2.8, contexte OpenGL Core 4.5. Centre RGB (0, 121, 241), CTest 3/3. |

  Une fois les dépendances locales d'AGENTS.md installées, compiler et installer Raylib 6.0 auprès d'un préfixe local. Les options X11 utilisées sous Linux sont `-DGLFW_BUILD_X11=ON -DGLFW_BUILD_WAYLAND=OFF`. Sous Windows la chaîne utilisée est Visual Studio 17 2022 x64.

  ```sh
  cmake -S /chemin/raylib-6.0 -B build-raylib -DBUILD_EXAMPLES=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/chemin/prefixe-raylib
  cmake --build build-raylib --config Release
  cmake --install build-raylib --config Release
  cmake -S . -B build-scene -DTINYTRACKS_SCENE_PROBE=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/chemin/prefixe-raylib
  cmake --build build-scene --config Release
  ctest --test-dir build-scene -C Release --output-on-failure
  ```

  Sous Linux sans écran, la commande de recette est `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --test-dir build-scene -C Release --output-on-failure`. Le rendu Linux a été validé avec un pilote logiciel. Aucun test de performance ou de pilote matériel Linux n'est déduit de cette recette.

- [x] P0.05 — Compiler la même scène sur Android ARM64 → APK lancé sur appareil réel, contrôle tactile démontré.

  Le projet de recette [Android](platforms/android/build.gradle) empaquette le même fichier C++ que la version desktop. L'APK de débogage utilise `NativeActivity`, le NDK `30.0.16248370`, CMake 4.1.2, l'ABI `arm64-v8a` et une API minimale de 24. Gradle 9.8.2, AGP 9.4.1 et le SDK Android 37.0 ont servi à la compilation. Raylib provient du commit vérifié en P0.04.

  ```sh
  gradle -p platforms/android "-PraylibDir=/chemin/raylib-6.0" assembleDebug
  adb install -r platforms/android/build/outputs/apk/debug/tinytracks-probe-debug.apk
  adb shell am start -W -n org.tinytracks.probe/android.app.NativeActivity
  ```

  Sur l'AYN Odin 2 Portal (Android API 33, Adreno 740), l'APK a affiché la scène. Deux contacts injectés via `adb shell input touchscreen swipe 960 540 960 540 140` sont passés par le chemin tactile Android de Raylib. Le journal a signalé un seul changement par contact et les trois captures `adb exec-out screencap -p` ont confirmé le passage du cube de bleu à orange puis à bleu. Les contrôles documentaires et les trois tests CTest passent également sur Windows et Linux.

  Le build Android standard de Raylib 6.0 active son chemin OpenGL ES 2. Le pilote de l'Odin expose OpenGL ES 3.2, ce qui ne valide pas à lui seul les shaders ES 3 dans Raylib. Cette preuve fait partie de P0.07. L'exécution sur un système Android API 24 n'a pas été testée.

- [x] P0.06 — Compiler la même scène en WASM/WebGL2 → navigateur affiche cube, souris/tactile et son après interaction.

  La scène C++ commune est compilée avec Emscripten 7.0.0 et le backend Web GLFW de Raylib 6.0. La boucle Web est cadencée par le navigateur et le développement local utilise le [canevas HTML](platforms/web/scene_shell.html). La souris et le relâchement du doigt changent la couleur du cube. La note de 660 Hz, générée par le code commun, est chargée lors de la première pression. Les événements Web sont traités directement pour capter les pressions courtes et respecter la politique audio du navigateur.

  ```sh
  # Dans un terminal où emsdk 7.0.0 est activé
  emcmake cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Release -DTINYTRACKS_SCENE_PROBE=ON -DTINYTRACKS_RAYLIB_SOURCE_DIR=/chemin/raylib-6.0
  cmake --build build-web
  python -m pip install -r tools/requirements-web.txt
  python tools/test_web_scene.py build-web
  ```

  Le [test navigateur](tools/test_web_scene.py) sert les trois livrables localement en HTTP et ouvre deux contextes Chrome indépendants, l'un à la souris et l'autre avec émulation tactile. Sur Chrome 158.0.8127.37, les deux contextes ont créé un WebGL2, affiché le passage de RGB (0, 121, 241) à (255, 161, 0) et fourni des échantillons audio non nuls après le premier geste (crête mesurée 0,188). La politique audio n'a pas été modifiée. La recette couvre Chrome de bureau avec tactile émulé. Firefox et les navigateurs mobiles restent à vérifier.

- [x] P0.07 — Tester chargement GLB, shaders, rendu hors écran, transparence, émissifs et reprise de contexte → résultats documentés par cible, compromis graphiques fixés.

  La [sonde Raylib](tests/probes/graphics_probe.cpp) charge le [GLB généré localement](tools/generate_graphics_fixture.py), vérifie ses trois sommets et son matériau émissif, compile un shader personnalisé et relit un framebuffer RGBA8. Les références RGB sont (128, 0, 127) pour le mélange alpha, (128, 64, 127) après addition, et (128, 63, 64) ou (64, 63, 128) pour les deux ordres de transparence 3D. Le triangle masqué par un objet opaque reste invisible.

  | Cible | Recette locale |
  |---|---|
  | Windows x64 | Intel HD Graphics 630, OpenGL 3.3 et GLSL 330. Deux créations de contexte et reconstructions des ressources. CTest 4/4. |
  | Linux x86_64 | Xvfb et Mesa llvmpipe 25.2.8, OpenGL Core 4.5 et GLSL 330. Deux créations de contexte et reconstructions des ressources. CTest 4/4. |
  | Android ARM64 | AYN Odin 2 Portal, API 33, Adreno 740, OpenGL ES 3.2 et GLSL ES 300. Trois cycles réussis dans le même processus : démarrage, retour au premier plan, destruction et remplacement EGL provoqués. |
  | Web wasm32 | Chrome 158.0.8127.37, WebGL2 et GLSL ES 300. Perte réelle provoquée par `WEBGL_lose_context`, restauration et seconde recette réussie dans la même page, témoin vert RGB (0, 128, 0) avant et après. |

  Reproduction desktop avec le paquet Raylib de P0.04 et les deux sondes activées :

  ```sh
  cmake -S . -B build-graphics -DTINYTRACKS_SCENE_PROBE=ON -DTINYTRACKS_GRAPHICS_PROBE=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/chemin/prefixe-raylib
  cmake --build build-graphics --config Release
  ctest --test-dir build-graphics -C Release --output-on-failure
  ```

  Sous Linux sans écran, préfixer CTest par `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a`. Pour le Web, reprendre la commande de configuration de P0.06 avec `-DTINYTRACKS_GRAPHICS_PROBE=ON`, compiler puis lancer `python tools/test_web_scene.py build-web --graphics`.

  Pour Android, préparer un worktree Raylib dédié sur `dbc56a87da87d973a9c5baa4e7438a9d20121d28` et y appliquer le [correctif de recette](platforms/android/raylib_es3.patch) avec `git apply --ignore-space-change`. Construire avec `gradle -p platforms/android "-PraylibDir=/chemin/raylib-corrige" -PgraphicsProbe=true assembleDebug`. Après installation, lancer `org.tinytracks.probe.graphics/android.app.NativeActivity`. Revenir à l'accueil et rouvrir l'application. Un premier contact relance le test, le second détruit puis remplace volontairement le contexte EGL dans la même activité. Le journal `adb logcat -s raylib` indique le résultat de chaque cycle.

  **Compromis graphiques :** retenir GLSL 330 / ES 300, framebuffer RGBA8, transparences triées de loin en près avec test de profondeur et écritures désactivées, émissifs LDR et halos additifs. L'importeur GLB de Raylib 6.0 ne récupère le facteur émissif que si le matériau déclare une texture émissive. Une texture blanche intégrée permet de conserver le facteur d'un matériau uniforme. Conserver les données CPU pour reconstruire les ressources GPU. La recette couvre les pertes provoquées et la reprise Android de la sonde. Elle ne mesure ni les performances ni les pertes spontanées liées au pilote. La décision sur le backend définitif reste en P0.10.
- [x] P0.08 — Faire deux prototypes artistiques low poly toy-like (variantes de matériaux/éclairage) avec un rail, un train, un sapin et une guirlande → direction visuelle sélectionnée (1er décembre 2026).

  **Recette P0.08 :** deux scènes originales produites par [art/prototypes/p008/prototype.py](art/prototypes/p008/prototype.py), sans assets externes ni génération d'image. Même géométrie low poly, caméra orthographique et deux variantes de palette, matériau et éclairage :

  | Variante | Matériaux et ambiance | Objets | Triangles | Taille GLB |
  |---|---|---:|---:|---:|
  | Pastel Toy | Couleurs douces, mat, jour | 200 | 12 264 | 185 968 octets |
  | Twilight Toy | Couleurs nocturnes, satiné, lumières chaudes | 200 | 12 264 | 185 912 octets |

  - [x] Géométrie créée par programme : plateau, rails ovales et traverses, locomotive, wagon, maison, sapins, cadeaux, guirlandes et lampadaires.
  - [x] Rendu de contrôle PNG de chaque variante (1400 × 1000), exécuté via VTK/EGL sur Linux.
  - [x] Export GLB de chaque variante et relecture réelle via trimesh : 200 maillages, 12 264 triangles et 54 éléments émissifs chacun ; repère glTF Y vertical.
  - [x] Générateur et [dépendances épinglées](art/prototypes/p008/requirements.txt) versionnés. Blob Git du générateur identique au script exécuté : 20c86744ddf5b65458673a56512d04fd41fa431d. Compilation Python et contrôle AST documentaire des 12 fonctions réussis.
  - [x] Direction visuelle retenue pour le développement : jouet miniature pastel, matériaux plastiques mats à satinés, chanfreins lisibles, palette chaude, nuit bleutée et éclairage doré. Les deux ambiances illustrent un même style et non deux moteurs ou jeux d'assets. Le choix reste ajustable après retour du propriétaire.

  Reproduction sur une machine hôte avec Python 3.13 (environnement réellement testé : 3.13.5) et un backend VTK compatible :

  ```sh
  python -m pip install -r art/prototypes/p008/requirements.txt
  python art/prototypes/p008/prototype.py build-art/p008
  ```

  Les sorties pastel.png, twilight.png, pastel.glb et twilight.glb sont générées localement. Les binaires de cette expérimentation ont été fournis au propriétaire séparément ; le dépôt conserve le générateur et les dépendances, pas les binaires. VTK, trimesh, NumPy et Pillow sont des outils de production expérimentaux, pas des dépendances d'exécution de TinyTracks. Les halos du rendu nocturne sont une postproduction 2D de contrôle : ils ne démontrent ni le bloom Raylib, ni l'occlusion des sources lumineuses, ni la performance du moteur. Les maillages sont une maquette statique, non un catalogue de pièces ferroviaires modulaires ; les pivots, connexions, animation et budgets du jeu seront traités dans leurs tâches dédiées. Le rendu manque encore d'ombres de contact et de finitions. P0.07 et la validation Raylib/plateformes restent ouvertes ; contrôle documentaire C++ Tree-sitter toujours indisponible, aucun nouveau C++ dans cette tâche. Aucun GitHub Actions utilisé.
- [x] P0.09 — Définir appareils/navigateurs de référence, budgets de performance et profils qualité → scène benchmark et protocole reproductible (1er décembre 2026).

  **Appareils et environnements de référence (proposés, non encore mesurés dans TinyTracks)**

  | Cible | Référence | Profil / objectif |
  |---|---|---|
  | Windows x64 | PC portable Asus ROG Strix GL553VD, GTX 1050, 8 Go de RAM, Windows 11 ; relever CPU et pilote au test | Normal, 60 FPS à 1080p |
  | Linux x64 | Machine de classe équivalente, GPU OpenGL matériel, distribution et pilote relevés ; si possible même matériel pour comparer | Normal, 60 FPS à 1080p |
  | Android ARM64 | Ayn Odin 2 Portal, si disponible pour la recette ; compléter avec un téléphone milieu de gamme de référence, modèle exact à identifier | Normal, 60 FPS ; Économique, 30 FPS sur appareil plus modeste |
  | Web desktop | Chrome/Chromium et Firefox stables au moment de la mesure sur le PC de référence, WebGL2 avec accélération matérielle | Normal, 60 FPS ; repli Économique |
  | Web Android | Chrome stable au moment de la mesure sur l'appareil Android de référence, WebGL2 matériel | Économique, 30 FPS ; Normal si budget tenu |
  | Hôte logiciel | Linux Mesa llvmpipe | Tests fonctionnels uniquement ; pas de seuil FPS de publication |

  Le PC et l'appareil Android sont des références proposées, pas des machines effectivement accessibles ici. Consigner versions de l'OS, navigateur, toolchain, GPU, pilote, RAM, fréquence écran, résolution, état énergétique, backend et commit. Ne pas assimiler un émulateur ou un rendu logiciel à un appareil réel.

  **Scénario de charge reproductible : TT-BENCH-1000**

  Générateur autonome : [tools/generate_benchmark.py](tools/generate_benchmark.py), Python standard, graine 20261201, format fixture_version 1 (fixture de test, distincte du futur format de sauvegarde). Terrain plat, dix boucles de 100 cellules espacées, 960 droits et 40 courbes ; 500 arbres, 500 maisons, 500 lampadaires et 500 cadeaux, sans occupation commune avec les voies ; dix locomotives et quarante wagons, une rame par boucle, vitesse initiale 2 cellules/s ; nuit à 21 h, neige à 50 %. Caméra centrée sur la grille. Les dimensions et trajectoires physiques des futurs modèles seront associées à ces données après P2 ; les positions sont des cellules abstraites, non des maillages ni une simulation exécutable. Les aiguillages et conflits de trafic seront couverts par un scénario complémentaire en P7.05.

  ```sh
  python tools/generate_benchmark.py build-benchmark/scene.json
  ```

  Recette locale réellement effectuée sous Python 3.13.5 :
  - [x] Compilation syntaxique Python.
  - [x] Deux exécutions indépendantes : JSON strictement identiques, 248 890 octets, SHA-256 4eef7c2507e0ea7ed8e7a4240fa0937c2c66ef38f65ef516280a3aa65660d8af.
  - [x] Vérification de 1 000 rails, 2 000 décors, 10 trains et 50 véhicules ; identifiants et occupations uniques, boucles fermées avec ports réciproques, quatre courbes par boucle et compositions valides.
  - [x] Cinq tests négatifs exécutés : rail manquant, cellule occupée deux fois, port cassé, train dupliqué sur une boucle, wagon manquant ; tous rejetés.
  - [x] Contrôle AST des en-têtes @param et @return des cinq fonctions Python.
  - [x] Blob Git du générateur identique au script exécuté : 8a0a47f4b81d228c475adf2eddd2912b5fc7e574.

  **Profils graphiques initiaux**

  | Paramètre | Économique | Normal | Élevé |
  |---|---|---|---|
  | FPS cible | 30 | 60 | 60 |
  | Résolution interne (hors UI, ratio conservé, pas de suréchantillonnage) | 720p max | 1080p max | Native, plafond 1440p |
  | Ombres | Contact simplifié | Directionnelles 1024² si backend validé | Directionnelles 2048² si validé |
  | Bloom | Désactivé | Demi-résolution | Demi-résolution |
  | Particules actives max | 500 | 2 000 | 5 000 |
  | Guirlandes | Émissifs | Émissifs + halos | Émissifs + halos |
  | Anticrénelage | Désactivé ou FXAA léger si budget | MSAA 4x si supporté et mesuré, sinon FXAA | MSAA 4x et/ou FXAA selon rendu et mesures |
  | Simulation | 60 Hz | 60 Hz | 60 Hz |

  L'UI reste à résolution native. Jour/nuit, météo, éclairage, trains et édition existent dans tous les profils. Ajuster automatiquement le profil uniquement si activé par le joueur ; utiliser hystérésis et délai, jamais changer de qualité à chaque image. Aucun profil ne doit changer la logique de simulation ou la sauvegarde. Ces plafonds et effets sont des objectifs à vérifier avec Raylib.

  **Budgets cibles (non mesurés)**

  | Indicateur | Économique (30 FPS) | Normal/Élevé (60 FPS) |
  |---|---:|---:|
  | Intervalle moyen des images cible | 33,33 ms | 16,67 ms |
  | FPS moyen minimum en mode plafonné (tolérance de mesure) | 29,5 | 59 |
  | P95 intervalle entre images | 40 ms | 20 ms |
  | P99 intervalle entre images | 66,7 ms | 33,3 ms |
  | Temps CPU simulation par pas, P95 | 3 ms | 2 ms |
  | Temps CPU total hors attente VSync, P95 | 25 ms | 12 ms |
  | Temps GPU par image, P95 si mesurable | 28 ms | 14 ms |
  | Draw calls moyens, tous passes incluses (objectif d'optimisation, non critère unique) | 200 | 350 |
  | Triangles soumis par image, toutes passes | 350 000 | 800 000 |

  Budgets mémoire indicatifs distincts des mesures de GPU : processus natif RSS en jeu au plus 512 Mio sur desktop et 384 Mio sur Android (relever également mémoire proportionnelle si disponible) ; mémoire linéaire WASM au plus 256 Mio, rapporter séparément mémoire JS et GPU si mesurables. Budget de ressources GPU estimées par allocations : 128 Mio en Économique, 256 Mio en Normal, 384 Mio en Élevé. Taille de transfert Web initiale compressée : objectif 20 Mio, assets facultatifs chargés à la demande ; taille du paquet natif hors SDK : objectif 100 Mio. Les budgets ne sont pas des limites de taille des mondes et peuvent être révisés sur mesures réelles. Les temps CPU/GPU se recouvrent, ils ne sont pas additionnés pour déduire le FPS.

  **Protocole de recette à implémenter/exécuter en P7.01/P7.02**

  1. Build Release du même commit et mêmes assets ; charger la fixture, vérifier les quantités, désactiver adaptation automatique, fixer la graine et le pas de simulation. Fermer les charges concurrentes significatives ; noter l'état thermique et d'alimentation. Résolution et profil fixes pour chaque essai.
  2. Préchauffer 15 secondes ; mesurer 60 secondes de caméra fixe cadrant toutes les voies, 60 secondes de parcours caméra déterministe (pan, zoom et orbite), puis 60 secondes nuit/neige avec toutes les rames actives et guirlandes. Capturer séparément la charge visible et totale ; pas d'actions manuelles pendant une mesure.
  3. Pour chaque séquence, collecter au minimum horodatage monotone, delta entre images, temps CPU hors attente, temps simulation, draw calls et triangles réellement soumis, mémoire et nombre de particules. Mesurer GPU avec timers compatibles lorsque disponibles ; sinon noter N/A (jamais zéro inventé). Web : rejeter les échantillons GPU disjoint si API disponible ; conserver onglet visible. Android : relever température/throttling si accessible.
  4. Faire trois répétitions par profil/cible, rapporter médiane des FPS moyens et des P95/P99 par répétition, minimum observé, pics mémoire, temps de chargement, et préciser cap FPS/VSync. Pour les budgets CPU/GPU, effectuer aussi une mesure sans limite FPS si supportée ; ne pas comparer sans distinguer les modes. Les critères FPS et percentiles portent sur le mode plafonné normal.
  5. Comparer aux budgets ; aucune régression de logique ferroviaire, texte lisible et commandes utilisables. Test de stabilité supplémentaire de 20 min sur Android et Web, relever mémoire et éventuel throttling. Documenter les anomalies et les écarts avant optimisation.

  **Statut :** les appareils de référence, budgets, profils et fixture de charge sont définis et le générateur a été exécuté avec succès. P0.09 est donc validée sur son périmètre de cadrage ; les performances en jeu, l'adaptateur d'import de la fixture vers le moteur, l'instrumentation et le parcours de caméra restent à réaliser dans les phases prévues. Aucun benchmark de FPS Raylib n'a été exécuté. Contrôleur C++ Tree-sitter toujours absent de l'environnement ; aucun C++ nouveau dans P0.09, contrôle documentaire Python effectué par AST. Aucun GitHub Actions utilisé.
- [x] P0.10 — Vérifier risques Web/Android et choisir version/backend Raylib définitif pour le socle → décision motivée, aucune cible reportée silencieusement (1er décembre 2026).

  **Décision technique :** retenir Raylib 6.0, commit exact `dbc56a87da87d973a9c5baa4e7438a9d20121d28`, et C++23 pour le socle. Cette décision s'appuie sur les recettes déjà effectuées et documentées en P0.03 à P0.07 ; aucune nouvelle compilation n'est nécessaire pour cette tâche de décision.

  | Cible | Backend retenu | Disposition à conserver |
  |---|---|---|
  | Windows | GLFW, OpenGL 3.3, GLSL 330 | Liaison statique ; WinMM ajouté explicitement. |
  | Linux | GLFW/X11, OpenGL 3.3 minimum, GLSL 330 | Recette effectuée sur Mesa Core 4.5 en rendu logiciel ; GPU matériel à mesurer en P7. |
  | Android ARM64 | NativeActivity, OpenGL ES 3, GLSL ES 300 | Appliquer le correctif versionné [raylib_es3.patch](platforms/android/raylib_es3.patch) au commit épinglé ; ne pas activer la macro de destruction forcée du contexte TINYTRACKS_ANDROID_CONTEXT_PROBE dans le jeu. |
  | Web wasm32 | Emscripten, backend Web GLFW, WebGL2, GLSL ES 300 | Boucle non bloquante, audio après geste utilisateur et reconstruction des ressources à la restauration du contexte. |

  La gestion de cycle de vie et le stockage restent à implémenter dans P1.05/P1.06/P1.08. Le correctif Android est une dépendance de construction à tracer et reproduire en P1.02/P1.04 ; une future version amont pourra le remplacer uniquement après recette. L'API minimale Android 24, Firefox et les autres GPU ne sont pas déclarés validés en l'absence de mesure ; les essais Android ont porté sur l'Odin (API 33), ceux du Web sur Chrome. Les performances restent à mesurer en P7.02. Aucun backend Vulkan, DirectX ou WebGPU supplémentaire n'est requis. Le choix technique n'implique pas que le jeu complet soit déjà portable.


- [x] P0.11 — Clôture par regroupement avec P0.08 et transfert du contrôle restant vers P1.08 (décision du propriétaire, 1er décembre 2026).

  La génération originale, les exports GLB et les rendus de contrôle existent déjà en P0.08 ; l'import GLB générique a été testé en P0.07. Le chargement effectif des modèles artistiques de P0.08 dans Raylib et leur reconstruction GPU restent à vérifier en P1.08 (sous-tâche explicite ci-dessous). Cette case signifie clôture administrative par transfert, pas une recette de ces modèles dans le moteur ni une validation des futurs rails modulaires. Les exigences de création originale, pivots, raccords et validation des assets restent applicables dans les tâches dédiées.

**Recette P0 :** les sondes communes de scène, entrée et chargement de ressource ont été exécutées sur les quatre plateformes selon P0.04–P0.07 ; choix technique acté en P0.10. Phase 0 clôturée sur décision du propriétaire, avec transfert explicite du chargement des prototypes artistiques en P1.08. Les risques résiduels et performances ne sont pas réputés résolus.

### Phase 1 — Socle multiplateforme et multilingue

- [ ] P1.01 — Créer arborescence, README, gitignore, fichiers CMake et presets → build propre reproductible.

  **Socle intégré à main après clôture de la phase 0.** Reprise du commit 71742e0 de la branche phase1/p101-socle ; les modifications de Codex sur les sondes et la documentation de phase 0 sont conservées.

  - [x] Arborescence prévue au § 5.7 réservée dans Git : src, assets, cmake et tests (fichiers .gitkeep uniquement dans les répertoires vides ; pas de modules métier factices).
  - [x] README.md : description, prérequis, commandes natives, organisation, licence et état réel du développement.
  - [x] .gitignore : sorties de compilation, caches et paramètres locaux ignorés ; modèles GLB, sources Blender et code non ignorés. Vérification réelle avec git check-ignore.
  - [x] CMakePresets.json : profils native-debug/native-release, presets configure/build/test, Ninja et répertoires de sortie distincts. CMakeLists.txt de la phase 0 conservé intégralement pour éviter les conflits avec Codex et préserver le contrôle obligatoire.
  - [x] CMake 3.31.6 : cmake --list-presets=all et ctest --list-presets reconnaissent les deux profils. Les trois nouveaux fichiers correspondent aux versions contrôlées localement.
  - [ ] Build propre et CTest depuis un clone complet : le 1er décembre 2026, archives des dépendances fournies par le propriétaire ; Tree-sitter 0.25.2 et tree-sitter-cpp 0.23.4 construits et installés hors ligne (deux en-têtes omis du paquet source de la grammaire restaurés depuis la version amont correspondante). Configuration CMake et builds Debug/Release du core réussis sur Debian 13.3/GCC 14.2 avec JSON et Catch2 locaux. CTest 6/6 dans chaque profil. Le checkout de recette a été reconstitué à partir des sources de phase 1 et des scripts CMake dont les SHA Git correspondent à main ; les deux sondes P0 ne sont pas présentes dans cette copie, le clone intégral n'a pas été effectué (DNS GitHub inaccessible). P1.01 reste ouverte pour la recette depuis un clone complet.

  Aucun workflow GitHub Actions créé. Les cibles applicatives et dépendances seront isolées en P1.02, les recettes Android/Web en P1.04. Aucun changement de code de phase 0. P1.01 reste ouverte jusqu'au build reproductible et aux tests obligatoires réussis.

  **Complément de recette du 1er décembre 2026 :** un dépôt Git local de 66 fichiers de sources de phase 1 a été créé depuis la copie de recette ; l'option `--repository file:///...` de [recipe_linux.py](tools/recipe_linux.py) a effectivement cloné cette source dans un répertoire neuf, configuré CMake, compilé l'exécutable Linux avec ses GLB et exécuté 15/15 CTest (GCC 14.2, Raylib 6.0 précompilé, Xvfb/Mesa). Ce clone était une **reconstitution locale partielle** comportant une fixture de modèles, pas le dépôt GitHub HEAD ni le véritable générateur P0.08. P1.01 reste ouverte pour la recette du clone GitHub complet et de la génération réelle.

- [x] P1.02 — Isoler les cibles core/app/render/tests, épingler Raylib, JSON et Catch2 → core compilable sans GPU.

  **Avancement (1er décembre 2026) :**
  - [x] Cibles CMake séparées dans [cmake/targets.cmake](cmake/targets.cmake) : tinytracks_core, tinytracks_render, tinytracks_app, tinytracks et tinytracks_tests. Le cœur ne dépend pas de Raylib ; les presets natifs activent le cœur et les tests sans GPU. Catch2 n'est pas lié au jeu. Les cibles propres dépendent toutes de check_coding_rules. Les sondes P0 sont conservées et utilisent des builds distincts.
  - [x] Dépendances FetchContent épinglées par SHA exact : Raylib 6.0 dbc56a87da87d973a9c5baa4e7438a9d20121d28 (zlib/libpng), nlohmann/json 3.12.0 55f93686c01528224f448c19128836e7df245f72 (MIT), Catch2 3.8.1 2b60af89e23d28eefc081bc930831ee9d45ea58b (BSL-1.0, tests seulement). Références Git vérifiées ; aucun code tiers copié dans le dépôt. Conserver les licences et notices en distribution.
  - [x] Le script [cmake/apply_raylib_patch.cmake](cmake/apply_raylib_patch.cmake) applique le correctif ES3 de P0.07 au checkout Android FetchContent ; la macro de destruction forcée du contexte n'est pas activée pour le jeu. Un override local doit être au commit Raylib retenu et déjà corrigé sur Android. Test d'idempotence du script effectué sur un patch synthétique, pas sur Raylib.
  - [x] Premier point d'entrée et bibliothèque de cœur en C++23, sans simulation anticipée. Le socle applicatif journalise le nom du projet et le backend compilé ; il ne crée pas de fenêtre (cycle de vie prévu en P1.05). Le test Catch2 vérifie l'identité et un round-trip JSON.
  - [x] Compilation et exécution autonomes du vrai fichier src/core/project_info.cpp, avec un programme de contrôle temporaire utilisant assert et sans dépendance GPU ni tierce, sous GCC 14.2.0 et Clang 17.0.0, -std=c++23 -Wall -Wextra -Wpedantic -Werror. Deux réussites. Vérification syntaxique de src/app/application.cpp et src/main.cpp avec les deux compilateurs, deux réussites. Les blobs de ces fichiers correspondent exactement aux fichiers contrôlés. Le module CMake est analysé en mode script, options désactivées.
  - [x] Recette CMake du core, Catch2 et import JSON : vrais CMakeLists.txt, cmake/targets.cmake, cmake/quality.cmake, cmake/catalogs.cmake et 24 fichiers C++ de phase 1 vérifiés par SHA contre le commit 670603a. Configuration avec les archives JSON 3.12.0 et Catch2 3.8.1 décompressées, via FETCHCONTENT_SOURCE_DIR_TINYTRACKS_JSON et FETCHCONTENT_SOURCE_DIR_TINYTRACKS_CATCH2. Debug et Release sous GCC 14.2 : 118 étapes de build chacune, CTest 6/6 dans chaque profil ; ldd sur tinytracks_tests ne montre aucune dépendance Raylib/OpenGL. Contrôleur documentaire : 10 autotests réussis, 24 sources, zéro violation. Critère du core sans GPU validé. La vérification syntaxique de raylib_renderer.cpp et backend_info.cpp contre les vrais en-têtes Raylib du commit retenu passe avec -Werror ; la liaison et le build graphique restent à recetter en P1.04/P1.14 (en-têtes système X11 absents).

  Commandes de reprise :
  ```sh
  python -m pip install -r tools/requirements-dev.txt
  cmake --preset native-debug
  cmake --build --preset native-debug
  ctest --preset native-debug
  cmake -S . -B build/app-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DTINYTRACKS_BUILD_APP=ON -DTINYTRACKS_BUILD_TESTS=ON
  cmake --build build/app-debug
  ctest --test-dir build/app-debug --output-on-failure
  ```
  Aucun GitHub Actions. Aucun résultat de performance déduit de ces contrôles.
- [ ] P1.03 — Ajouter outils de formatage, analyse statique, sanitizers et tests locaux CMake/CTest → contrôle automatique reproductible.

  Avancement : [cmake/quality.cmake](cmake/quality.cmake), .clang-format et .clang-tidy ajoutés. Diagnostics /W4 ou -Wall/-Wextra/-Wpedantic sur les cibles propres ; options TINYTRACKS_FORMAT_CHECK (clang-format --dry-run --Werror), TINYTRACKS_CLANG_TIDY (analyse des cibles propres) et TINYTRACKS_SANITIZERS (ASan/UBSan natifs GCC/Clang, rejet explicite des cibles incompatibles). Le contrôle documentaire obligatoire reste inchangé. Recette réelle : module CMake exact (blob 0ecff9d31d4a3673d19c0d35983c00912130b744) testé sous GCC 14.2 avec une bibliothèque et un exécutable synthétiques instrumentés, CTest 1/1 réussi. Tree-sitter est maintenant installé : 10 autotests et 24 sources conformes. Le build CMake Debug du core reconfiguré avec TINYTRACKS_SANITIZERS=ON passe 6/6 tests CTest (cibles propres instrumentées, Catch2 non instrumenté). clang-format et clang-tidy restent absents ; leur recette est encore à effectuer. Les outils de qualité facultatifs ne sont pas activés par défaut pour ne pas imposer leur installation aux builds de jeu.

  Recette Linux complémentaire du 1er décembre 2026 (sur copie locale, et non HEAD complet) : build GNU GCC 14.2 puis Clang 17 en `-std=c++23 -Werror`, modèles Pastel/Twilight distribués via la cible P0.08 avec une fixture contrôlée, 15/15 tests CTest après correction de la collision entre deux instances Xvfb lancées en parallèle. Les tests GPU partagent désormais un `RESOURCE_LOCK tinytracks_gpu_display` dans CTest. Contrôle documentaire 43 sources, 0 violation et 10 autotests. `clang-format` et `clang-tidy` sont absents de l'environnement et n'ont pas été remplacés par des vérifications moins strictes : **P1.03 reste ouverte**.
  
  **Instrumentation Clang 17 complémentaire :** configuration Debug CMake du cœur et des tests avec `-Werror -fsanitize=address,undefined -fno-omit-frame-pointer`, build réussi et 11/11 CTest réussis dans la copie locale. Aucun constat de fuite ou de comportement indéfini au cours de cette recette. Les contrôles `clang-format` et `clang-tidy` demeurent à exécuter sur le HEAD complet avant clôture P1.03.

  **Analyse complémentaire Linux au 1er décembre 2026 :** les 16 unités de compilation propres au socle ont été examinées via `clangd 17 --clang-tidy --check`, avec `.clang-tidy` du dépôt et `compile_commands.json` généré dans CMake. Une conversion implicite `int → float` détectée dans le renderer a été corrigée (commit P1.08). Le contrat C `tinytracks_web_begin` distinguait deux `const char*` adjacents (clé texte et octets binaires) ; l'argument de données est désormais `const void*`, sans changement de son ABI C, et le faux pont de test effectue une conversion explicite. L'analyse de ce test passe désormais, sans suppression ni exclusion d'avertissement. Un diagnostic de fonctionnalité interne `ExpandDeducedType` subsiste dans `raylib_model.cpp` lorsque `clangd --check` tente certains refactorings, distinct d'un avertissement de compilation ou de clang-tidy. **P1.03 reste ouverte** : `clangd` n'est pas le programme autonome `clang-tidy`, et les exécutables `clang-format` et `clang-tidy` manquent dans cet environnement. CTest Linux sur la copie locale du socle : 16/16 après les corrections, sans violation documentaire.

- [x] P1.04 — Recette locale Linux native, exécutable et CTest vérifiés avec Raylib officiel précompilé ; compilation Raylib depuis ses sources et recettes des autres cibles reportées.

  Avancement : [tools/build_local.py](tools/build_local.py) pilote les builds locaux Windows/Linux (Ninja/CMake/CTest), Web (emcmake, HTML/JS/WASM) et Android (Gradle, mode gameBuild, APK ARM64) ; Debug/Release, vérification des artefacts, arrêt sur erreur, --dry-run. Les sondes P0 restent disponibles dans leur mode dédié. Le shell HTML et le manifeste Android sont adaptés à la cible applicative. Recette effectuée : py_compile, quatre dry-runs Debug réussis et rejet d'un argument CMake Android non supporté ; blob exact 44423f97c3a2622ddb03b41aa6f5ad1cc2773ff5. Le core et les tests natifs compilent désormais hors ligne sous Linux. La configuration Raylib Desktop/X11 à partir de l'archive source fournie échoue sur RandR headers not found ; les en-têtes Xrandr, Xinerama, Xcursor, XInput, X Shape et GL sont absents de l'environnement. Recette complémentaire : exécutable graphique Linux Release compilé et exécuté avec le paquet officiel précompilé de Raylib 6.0 ; CTest 7/7. La compilation de Raylib depuis ses sources reste bloquée sur les en-têtes système. Gradle, Emscripten et Windows restent à recetter. Ce constat historique est supersédé pour le périmètre Linux par la recette ci-dessous ; les autres builds restent reportés. Aucun GitHub Actions.

- [x] P1.05 — Implémenter App init/frame/shutdown, horloge fixe et gestion pause/reprise → test de delta anormal et suspension.
  Composition : [GameSession](src/app/game_session.hpp) utilise effectivement FrameLoop, distribue le nombre de pas fixes à l'état de présentation, suspend la simulation et supprime les gestes maintenus à la reprise. Tests avec renderer fictif réussis.
  Avancement : [FrameClock](src/core/frame_clock.hpp) à 60 Hz, delta maximal 250 ms, maximum de huit pas et abandon de l'excédent ; [FrameLoop](src/app/frame_loop.hpp) init/frame/pause/resume/shutdown, reprise sans dette temporelle. Tests autonomes réellement exécutés (voir recette partagée ci-dessous). Raccordement écrit dans application.cpp et RaylibRenderer ; syntaxe native du lanceur vérifiée sous GCC et Clang. Critère autonome (delta anormal et suspension) validé ; recette des événements système réels et de la fenêtre encore ouverte en P1.04/P1.10.
- [x] P1.06 — Services stockage/ressources/cycle de vie et adaptateurs Linux → tests avec faux services et fichiers réels.
  Avancement : [contrats](src/platform/common/services.hpp) IResources/IStorage et LifecycleSample sans API hôte ; réponses de stockage à récupérer par poll (une requête à la fois), erreurs typées. [FileStorage/FileResources](src/platform/desktop/file_services.hpp) natifs : lecture bornée à 32 Mio, clés sûres, fichier temporaire puis remplacement, pas de suppression de l'ancien fichier en cas d'échec. Tests de fichiers réels et de requêtes en attente réussis sur Linux. Complément P1.06 : [HostServices](src/platform/common/host_services.hpp) est désormais possédé par GameSession et construit par le lanceur. Sous Windows/Linux, résolution LOCALAPPDATA ou XDG_DATA_HOME avec repli Linux HOME/.local/share ; pas de repli vers le répertoire courant. Copie des assets à côté de l'exécutable natif. Android : accès aux assets APK via AAssetManager et stockage sous NativeActivity.internalDataPath/tinytracks. Web : [WebStorage](src/platform/web/web_storage.hpp), pont [IDBFS](platforms/web/storage.js) et bibliothèque JS, assets embarqués ; initialisation et synchronisation asynchrones, une requête à la fois, confirmation après syncfs(false), erreurs typées, arrêt des écritures après échec de synchronisation. Les sauvegardes métier, récupération après corruption, conflits entre onglets et persistance effective après rechargement relèvent de P4.03/P4.04. Recette réelle : CMake Release Linux GCC 14.2 avec Raylib précompilé, 33 fichiers C++ de phase 1/0 violation, 10 autotests Tree-sitter, CTest 10/10 (nouveaux tests C++ des dossiers et du faux pont, et test Node du protocole JS avec système IDBFS simulé). Les sources modifiées correspondent aux blobs testés. Aucun vrai module WASM, IndexedDB réel ni APK exécuté dans cette recette ; le build Android/Web et la recette sur appareil restent ouverts. La recette Linux est désormais validée dans le périmètre révisé ; les recettes Android/Web/Windows restent reportées.
- [x] P1.07 — Normaliser souris et clavier Linux en actions communes → tests unitaires et recette native. Tactile et autres plateformes reportés.
  Avancement : [InputMapper](src/platform/common/input.hpp), clic/tap, pan, orbite souris, zoom molette/pincement, annulation et recentrage, seuil de glissement et suppression du clic synthétique tactile. Tests unitaires simulés réussis. Échantillonnage Raylib ajouté dans raylib_renderer.cpp ; La recette souris/clavier Linux a été réalisée ci-dessous ; le tactile réel et les autres plateformes restent à recetter, notamment les contacts très brefs.
- [x] P1.08 — [Linux] Gérer les ressources RAII, les erreurs, le cache et sa restauration GPU ; afficher les GLB réels et les distribuer automatiquement avec l'application.
  Avancement : [ResourceCache](src/rendering/resource_cache.hpp) avec propriété unique, identifiants/descripteurs stables, conflits, libération, invalidation après perte de contexte, restauration et reprise après erreur. Faux chargeur et compteurs de destruction testés. Complément P1.08 : [RaylibModel et RaylibModelLoader](src/rendering/raylib_model.cpp) implémentent la fabrique concrète et la propriété RAII de GLB statiques originaux sans textures propres ni squelette. Les facteurs émissifs uniformes sont récupérés depuis les métadonnées GLB (contournement de la limitation Raylib 6.0), sans prétendre produire les halos ou un éclairage nocturne. Après destruction du contexte, les allocations CPU sont libérées sans appeler OpenGL ; le cache conserve les chemins et recharge les modèles à la recréation. Le chargeur est limité aux assets internes de confiance : il ne constitue pas un validateur glTF généraliste pour des imports utilisateur. La recette graphique [model_cache_test.cpp](tests/integration/model_cache_test.cpp) est distincte de la scène interactive actuelle ; intégration au renderer applicatif et gestion des événements réels Android/Web encore à réaliser.
  - [x] Clôture de la distribution P0.08 depuis un build propre : `art/prototypes/p008/prototype.py --glb-only` exporte désormais Pastel et Twilight sans fenêtre, VTK ni Pillow ; la cible CMake `tinytracks_p008_assets` doit régénérer les deux GLB dans le dossier de build puis les distribuer automatiquement avec l'exécutable Linux. `tools/test_p008_models.py` contrôle les 200 maillages, 16 matériaux, émissions, absence de dépendances glTF externes et égalité SHA-256 entre fichiers générés et distribués. Le test GPU `tinytracks_model_cache_test` est isolé sous Xvfb comme le test d'interface. **Recette locale effectuée sur une copie de travail du socle** : compilation GCC 14.2/Raylib 6.0 précompilé, 15/15 CTest après correction de l'absence de DISPLAY, 43 sources/0 violation documentaire, 10 autotests. Le test de falsification d'un modèle échoue comme attendu ; repli de la scène en l'absence du GLB et test UI réussis. IMPORTANT : pour cette recette, le script générateur du dépôt a été temporairement remplacé dans la copie locale par une fixture qui recopie les GLB Pastel/Twilight précédemment validés ; **le nouveau code du générateur lui-même, le HEAD complet et le clone GitHub propre ne sont donc pas encore recettés**. Cette réserve historique sur l'export réel est levée par la recette Linux complémentaire ci-dessous ; la vérification du HEAD GitHub intégral reste suivie en P1.01/P1.13.
  - [x] Intégration du cache dans la fenêtre Linux (recette du 1er décembre 2026) : `RaylibRenderer` possède maintenant `RaylibModelLoader` et `ResourceCache`, charge le prototype `assets/models/pastel.glb` après création du contexte, dessine le GLB quand il est disponible et libère la ressource GPU **avant** `CloseWindow`. En l'absence de fichier, la scène de primitives reste utilisable ; en cas d'erreur de chargement, le renderer journalise l'échec et ne dessine aucun modèle invalide. Le cercle de picking reste visible par un repère 2D projeté après le dessin 3D, y compris si un modèle masque le sol. Les fichiers C++ modifiés ont été compilés sous Linux avec Raylib 6.0 précompilé, GCC C++23 ; contrôle documentaire 43 fichiers/0 violation, 10 autotests. Sous Xvfb/Mesa : CTest 14/14 ; test graphique complet `tools/test_linux_ui.py` réussi avec le GLB Pastel Toy généré et à nouveau sans ce fichier (repli). Les deux fichiers C++ versionnés correspondent exactement aux blobs compilés et testés. La validation de fermeture/réouverture de contexte GPU pour les modèles est déjà couverte par `model_cache_test.cpp` ; elle reste distincte de l'application interactive. Les GLB ne sont pas conservés comme binaires Git, mais générés puis distribués automatiquement lors du build Linux ; la vérification du HEAD complet reste en P1.01/P1.13.
  - [x] Reprendre sur Linux le contrôle transféré depuis P0.11 : générer les GLB Pastel Toy/Twilight Toy avec le script P0.08, charger dans Raylib au moins un rail, une locomotive et un arbre (ou les scènes complètes), contrôler le rendu, la géométrie, les matériaux et la reconstruction après reprise de contexte ; documenter les résultats par cible et conserver les commandes et rendus de contrôle. Corriger l'export émissif si nécessaire selon P0.07.
    - [x] Linux : deux GLB originaux déjà générés en P0.08, chargés réellement via ResourceCache et Raylib 6.0 précompilé. Vérifications : 200 maillages, 12 264 triangles, 16 matériaux et un matériau Raylib par défaut, 54 maillages avec facteur émissif non nul, limites géométriques, absence de fichier, conflit d'identifiant, réutilisation et libération. Fermeture du contexte puis invalidation CPU, nouvelle fenêtre et restauration des deux modèles : 157 524 pixels hors fond pour chaque variante, empreintes de framebuffer identiques avant/après pour chaque modèle et distinctes entre les palettes. PNG avant/après identiques par SHA-256 (Pastel : 999669dc6a15f58b3b2ba2810cbac05ace577365abc7c17840687dc342cc501c ; Twilight : c960d4e4e075d578241f12700a34a0df8a2090631d20fd58213cb3266d80d221). Captures conservées dans la conversation. Rendu du shader Raylib par défaut, sans halos.
    - [x] CMake Release/GCC 14.2 sous Linux Xvfb/Mesa logiciel : build réussi, contrôle documentaire 27 fichiers de phase 1/0 violation, 10 autotests, CTest 8/8. Copie locale de phase 1, sans les deux sondes P0 ; sources modifiées vérifiées par SHA Git. Recette reproductible via TINYTRACKS_PROTOTYPE_DIR (voir docs/BUILD.md).
    - **Portages différés** : Windows, Android et Web n'ont pas reçu cette recette de perte/restauration réelle de contexte. Une fermeture/recréation volontaire Linux ne prouve pas la reprise WebGL/EGL ; les cibles correspondantes seront recettées lors de leur portage.
  **Clôture Linux P1.08 (1er décembre 2026) :** le générateur réel `art/prototypes/p008/prototype.py` a été reconstruit localement **octet pour octet** (blob SHA Git `a8936a09edb97ad13e061b4cd2069c659fd92891`). Deux exports indépendants en mode `--glb-only` produisent les mêmes GLB que les prototypes P0.08 : Pastel SHA-256 `6234741db3a9510f5b3538239fe8c22a056d7dd50831ec28451c3850632f529c`, Twilight SHA-256 `bef8bd4310ea584d9bd399559ae215d716a094f9d6572663c35dc0e99d207edf`. **Vrai générateur, aucune fixture de copie.** Un clone Git local *partiel* du socle, nouveau répertoire de build Linux Release, GCC 14.2, Raylib 6.0 précompilé, génération et distribution automatique, cache/restauration GPU et scène interactive sous Xvfb/Mesa : 15/15 CTest ; puis correction de l'asset relatif au CWD en utilisant `GetApplicationDirectory()` avec `std::error_code`. La recette ajoutée `tinytracks_linux_ui_from_root` compare le rendu depuis la racine du dépôt à celui depuis le dossier du binaire : **16/16 CTest réussis**, vérification négative réussie (en retirant temporairement le GLB, la comparaison échoue). Analyse de `raylib_renderer.cpp` par `clangd --clang-tidy` : une conversion implicite détectée puis corrigée, zéro diagnostic après correction. Contrôle documentaire : 43 sources, zéro violation ; 10 autotests. Sources C++ et script de recette vérifiés par blob SHA contre les modifications versionnées. Le rechargement après fermeture/recréation est testé par `model_cache_test.cpp`. **P1.08 validée uniquement pour Linux.** Il reste en P1.01/P1.13 la compilation de HEAD intégral depuis GitHub et en P1.03 les exécutables `clang-format`/`clang-tidy`, absents de l'environnement. Les événements réels de perte de contexte Android/Web sont explicitement différés.

- [x] P1.09 — Créer catalogues de traductions en/fr, fallback, formatage et choix de locale → tests de clés, accents et paramètres.
  Avancement : [en.json](assets/i18n/en.json) et [fr.json](assets/i18n/fr.json), [Catalogs](src/i18n/catalog.hpp), choix BCP 47/langue de base/anglais, repli par clé, UTF-8, formatage nommé, pluriels entiers FR/EN et sélection à chaud. Catalogues générés en C++ par le build pour éviter des accès aux assets au démarrage sur les quatre cibles. Tests C++ réels GCC/Clang avec sanitizers réussis. Choix de la locale via le lanceur natif (std::locale), navigator.language sur Web et option TINYTRACKS_LOCALE ; comportement de la locale Android et rendu des glyphes à recetter en P1.10. Critère autonome clés/accents/paramètres validé.
- [x] P1.10 — UI minimale responsive : bouton, panneau, label, slider, layout, capture des entrées → menu bilingue utilisable à la souris sous Linux. Tactile reporté.
  Avancement : [MenuLayout/MenuController](src/ui/menu.hpp) pour panneau, label, boutons langue/recentrage/orbite et slider de zoom, dimensions responsives, capture jusqu'au relâchement. GameSession traduit et transmet le menu au renderer, ne sélectionne pas le monde pendant un geste UI. Tests avec faux renderer : clic de langue, glissement du slider hors panneau, picking hors UI, viewport 240×160, reprise sans tap fantôme. Rendu Raylib du panneau, des boutons, du curseur et des labels écrit ; compilation, affichage, glyphes et saisie souris/clavier Linux vérifiés dans la recette ci-dessous.
- [x] P1.11 — Ajouter pseudo-locale et vérificateur de catalogues dans le build local → échec contrôlé pour une clé manquante ou paramètre incorrect.
  Avancement : [verify_catalogs.py](tools/verify_catalogs.py) vérifie JSON, clés, doublons, paramètres et paires de pluriels ; produit le catalogue pseudo qps-ploc et le header C++ déterministe dans generated/. Exécution réelle : sept clés FR/EN/pseudo conformes, cas invalides rejetés, test C++ de la pseudo-locale réussi. Cible CMake check_catalogs ALL et test catalog_validation intégrés via cmake/catalogs.cmake. Recette réelle du module exact en projet CMake isolé : build + CTest 2/2 réussis ; suppression de ui.menu.zoom en français provoquant un échec du build ; restauration de la clé, build + CTest 2/2 réussis. Paramètres incorrects rejetés par les autotests du vérificateur. Critère de cette tâche validé ; build global toujours bloqué par Tree-sitter.
- [x] P1.12 — Implémenter caméra orthographique, pan, zoom, orbit, recentrage et picking du sol → démonstration navigable sans pose involontaire.
  Composition : caméra pilotée par GameSession à partir des entrées hors UI ; slider de zoom logarithmique et bouton tactile de rotation. Le picking est utilisé pour une sélection de contrôle, pas un placement.
  Avancement : [CameraController](src/rendering/camera.hpp), mathématiques orthographiques sans Raylib, pan, orbite, zoom borné, recentrage, lissage et picking sur Y=0. Tests mathématiques réussis. Démonstration écrite avec plateau, rail, locomotive et arbre en primitives, caméra interactive et picking ; capture UI testée sans GPU. Démonstration graphique exécutée sous Linux avec Raylib 6.0 précompilé : fenêtre réelle 960×600, rotation, zoom, pan, recentrage, picking au sol, redimensionnement 640×400 et fermeture avec code 0. Captures successives et clics souris injectés par XTest ; changement de langue sans modification de la zone de monde hors panneau. Critère de démonstration validé ; gestes tactiles réels à vérifier en P1.07/P1.10.
- [ ] P1.13 — Documenter commandes de compilation, lancement et dépannage par cible → un clone neuf peut être compilé.
  Guide [docs/BUILD.md](docs/BUILD.md) présent ; nouvelle [recette Linux](tools/recipe_linux.py) autonome, avec choix d'un clone Git neuf, dossier de build neuf, compilation de l'app, génération des GLB, CTest complet et vérification de leur distribution. `--dry-run` exécuté sur la copie locale ; **le clone GitHub neuf et l'exécution du générateur réel restent à contrôler** faute d'accès réseau sortant depuis ce conteneur. P1.13 reste ouverte tant que le guide n'a pas été vérifié sur cette voie complète.

- [x] P1.14 — Définir la frontière de rendu IRenderer et son implémentation RaylibRenderer → aucune dépendance Raylib dans le métier, un seul backend initial, test de compilation du core indépendant.
  Avancement : [IRenderer](src/rendering/renderer.hpp) reçoit un RenderFrame en lecture seule (caméra, UI, sélection, horloge) sans type Raylib ; GameSession ne dépend que de cette interface. Test réel avec FakeRenderer, sans GPU. [RaylibRenderer](src/rendering/raylib_renderer.cpp) écrit et intégré à tinytracks_render ; aucun type Raylib dans le contrat métier. Lanceur natif et point d'entrée vérifiés syntaxiquement sous GCC et Clang, mais backend Raylib non compilé ici. Vérification syntaxique réussie sous GCC 14.2 avec les véritables en-têtes Raylib fournis, -std=c++23 -Wall -Wextra -Wpedantic -Werror. Liaison et rendu intégrés vérifiés en Release Linux avec le paquet officiel précompilé ; CTest 7/7 dont tinytracks_link_probe. Le core reste compilable et testable indépendamment de Raylib. Critère P1.14 validé. Les autres plateformes restent à recetter en P1.04. Le chargeur concret GLB et la restauration GPU des ressources restent en P1.08.


**Recette autonome partagée (1er décembre 2026) :** [phase1_headless.cpp](tests/unit/phase1_headless.cpp), compilé et exécuté sous GCC 14.2.0 et Clang 17.0.0 avec -std=c++23 -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer. Deux exécutions réussies : horloge, entrées, caméra, stockage et cache. Tests de valeurs anormales, suspension, tap/drag/pinch, limites de caméra, lecture/remplacement réel de fichiers, rejet de chemins, conflits et échec/reprise du cache. Blobs Git identiques aux sources exécutées. Le test est aussi enregistré dans CTest et dépend du contrôleur documentaire ; cette dernière recette n'a pas été exécutée ici (Tree-sitter et dépendances FetchContent absents). La compilation directe est une preuve complémentaire, pas une désactivation du contrôle. Aucun GPU ni SDK cible utilisé.

**Recette complémentaire :** [session_test.cpp](tests/unit/session_test.cpp), compilé et exécuté sous GCC 14.2.0 et Clang 17.0.0 avec -std=c++23 -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer. Deux réussites avec les catalogues générés réellement ; blobs Git identiques aux sources exécutées. Test CTest enregistré. Aucune fenêtre ni GPU utilisé ; CMake complet non exécuté.

**Recette graphique Linux complémentaire (1er décembre 2026) :** archive officielle Raylib 6.0 Linux amd64 fournie par le propriétaire, SHA-256 conforme à l'actif de release GitHub ; en-têtes raylib.h et rlgl.h identiques aux sources du commit retenu. Nouveau mode optionnel [cmake/raylib_prebuilt.cmake](cmake/raylib_prebuilt.cmake), empreintes des fichiers vérifiées, mode source inchangé. CMake Release, GCC 14.2, 7/7 CTest dont liaison Raylib ; 10 autotests Tree-sitter, 24 sources de phase 1, zéro violation (copie de recette vérifiée par SHA, sans les deux sondes P0). Exécution réelle sous Xvfb, Mesa llvmpipe 25.0.7 OpenGL Core 4.5, profil Raylib OpenGL 3.3, tests par événements XTest et captures successives : FR/EN, rotation, zoom, sélection au sol, recentrage, pan, resize et fermeture propre code 0. Captures conservées dans la conversation, pas encore versionnées. Pas de mesure de performance sur GPU matériel, de validation tactile, de restauration réelle de contexte ni de GLB artistiques dans cette recette. Commandes dans docs/BUILD.md.

**Reprise de recette Linux (1er décembre 2026) :** build Release neuf sur la copie locale de recette du socle, GCC 14.2, Raylib 6.0 officiel précompilé, dépendances locales JSON et Catch2 ; 13/13 tests CTest. Ajout du script [test_linux_ui.py](tools/test_linux_ui.py), vérifié par SHA Git (16d056bc8ed80cd0c3306f3041db85884b8a09ce) et de l'option `TINYTRACKS_LINUX_UI_TEST` (désactivée par défaut, Xvfb et modules Python Pillow/python-xlib requis). Réexécution réelle du build et de CTest : 14/14, dont `tinytracks_linux_ui` (14,03 s). Contrôle documentaire obligatoire : 43 sources, zéro violation, 10 autotests. Le script injecte les événements souris/clavier XTest dans la véritable fenêtre Raylib, contrôle les variations du framebuffer, capture les onze états et vérifie une fermeture code 0. Contrôles effectués : bascule FR/EN, accents français inspectés visuellement, clic de langue sans modification du monde hors panneau, orbite, slider, picking, Échap, R, pan, molette, redimensionnement 960×600 → 640×400, menu après resize. Les sources du renderer, de GameSession, des entrées, des services Linux et les tests de phase 1 correspondent aux blobs du dépôt. Le nouveau script respecte les conventions documentaires françaises et a été exécuté avec le même contenu que celui versionné. Les commandes sont dans [docs/BUILD.md](docs/BUILD.md). Les tests de la copie locale ne couvrent pas les dernières modifications de phase 2 (catalogue des rails et sondes P0 absents ou non actualisés) ; ne pas assimiler 14/14 à un build du HEAD complet. Les outils clang-format et clang-tidy et le clone direct complet restent indisponibles.

**État du périmètre Linux immédiat : 11/14 tâches validées.** P1.08 est validée sur Linux après recette du vrai générateur, du cache et des deux conditions de lancement. P1.01 (clone complet/build HEAD), P1.03 (clang-format/clang-tidy et contrôle HEAD) et P1.13 (guide vérifié sur le clone GitHub complet) restent ouvertes. Les tests de stockage et cycle de vie simulés/locaux, les commandes clavier/souris et l'UI bilingue Linux permettent de valider P1.06/P1.07/P1.10 sur la cible retenue ; P1.04 est validée pour le mode Linux précompilé seulement. Le portage et les recettes des autres plateformes sont différés : Windows, Android, Web, tactile, stockage spécifique et perte de contexte réelle des plateformes mobiles/Web. Ne pas clôturer la phase 1 tant que les trois tâches restantes n'ont pas leur recette Linux.

**Historique de la recette avant réorientation Linux :** fenêtre/canvas, caméra interactive, menu en français/anglais et build des quatre cibles ; tests du core et de localisation verts. Au 1er décembre 2026, 6/14 tâches validées sur leurs critères (P1.02, P1.05, P1.09, P1.11, P1.12, P1.14), 8 ouvertes. Les tests autonomes ne constituent pas une recette graphique ou multiplateforme. Sur décision explicite du propriétaire du 1er décembre 2026, la phase 2 peut démarrer sur le core métier indépendant des plateformes, sans clôturer artificiellement la phase 1. Les huit tâches ouvertes et leurs critères sont conservés pour une reprise parallèle par Codex ; la recette de phase 1 demeure requise avant la recette multiplateforme de phase 2. Les archives fournies ont permis l'installation hors ligne de Tree-sitter et le build du core. Le terminal ne peut toujours pas télécharger les dépendances ; la compilation de Raylib depuis ses sources bloque sur les en-têtes système X11/OpenGL ; le build graphique Linux est validé avec le paquet officiel précompilé. SDK Android et Emscripten indisponibles. La scène interactive de phase 1 utilise encore des primitives. Les GLB artistiques sont désormais chargés, rendus et restaurés par le cache concret dans la recette Linux distincte P1.08 ; intégration applicative, recette multiplateforme et validation des adaptateurs de stockage Android/Web restent ouverts.

### Phase 2 — Monde, rails et éditeur de circuit

**Démarrage autorisé le 1er décembre 2026 :** développer le métier et l'éditeur sans attendre la recette complète de phase 1. Ne pas supprimer ni cocher les tâches différées de phase 1 ; coordonner les modifications de CMake et du plan avec la reprise parallèle de Codex.

- [x] P2.01 — Créer types d'identifiants, coordonnées de grille et monde par zones → ajout/retrait et limites testés.

  **Décisions et réalisation (1er décembre 2026) :** [InstanceId/TypeId](src/core/identifiers.hpp), [GridCell/ZoneCoord](src/world/grid.hpp), [World](src/world/world.hpp) et [mutations du monde](src/world/world.cpp). Identifiant d'instance entier non signé 64 bits, zéro réservé ; clé de type ASCII stable, segments minuscules séparés par des points, 96 octets maximum. Repère X/Z horizontal, niveau Y entier signé, zone de 16×16 cellules horizontales contenant tous les niveaux. Division arrondie vers moins l'infini pour les coordonnées négatives. Zones et instances ordonnées, allouées à la demande ; index global par identifiant, retrait de la zone lorsqu'elle est vide. Budgets de sécurité configurables : par défaut X/Z ±1 000 000 cellules, niveau ±256, 4 096 zones non vides et 100 000 instances simultanées ; valeurs provisoires à réévaluer en P7 sur mesures, pas une dimension fixe du format ni une garantie de performance. L'ancrage définit la zone propriétaire. Les types Rail et Decoration partagent le stockage spatial ; la géométrie des ports, orientations, empreintes et collisions relève de P2.02/P2.06, la sérialisation des identifiants en chaînes décimales de P4. Les IDs sont fournis par l'appelant, pas encore générés par l'éditeur.

  **Recette réelle :** [world_test.cpp](tests/unit/world_test.cpp), intégré à tinytracks_core/tinytracks_world_tests et CTest. Frontières positives/négatives, reconstruction exacte aux extrêmes int32, identité 64 bits supérieure à 2^53, doublons entre zones, identifiants et catégories invalides, coordonnées hors limites, saturation du nombre de zones/objets, refus sans mutation, suppression et réutilisation des budgets. Compilation autonome GCC 14.2 et Clang 17 en C++23, avertissements -Werror et ASan/UBSan : deux exécutions réussies. CMake Release Linux GCC 14.2, Raylib officiel précompilé, Xvfb/Mesa logiciel : build réussi, CTest 11/11 (incluant les recettes antérieures), Tree-sitter 10 autotests et 38 fichiers C++ de phases 1/2 sans violation. Copie locale de recette sans les deux sondes P0 ; empreintes des nouveaux fichiers identiques aux blobs versionnés. Aucun test matériel Android/Windows/Web effectué. Critère métier de P2.01 validé ; les recettes multiplateformes restent ouvertes.
- [ ] P2.02 — Étendre les dimensions, ports, orientations, empreintes et règles de compatibilité au catalogue ferroviaire riche → tests de transformations, raccords obliques et fermeture de circuits.

  **Historique :** le sous-ensemble cardinal ci-dessous a été réalisé et testé (commit ad89e5e). Suite à la demande du propriétaire d'un catalogue inspiré de Trixbrix, la tâche est rouverte : ce sous-ensemble n'est pas le contrat définitif pour les pièces obliques. Conserver les tests de régression existants, adapter le code et l'index spatial sans perdre les invariants de P2.01.

  **Contrat géométrique historique, avant extension (1er décembre 2026) :** [track_geometry.hpp](src/railway/track_geometry.hpp). Cellule carrée de 1 unité de monde ; pivot au centre de la cellule d'ancrage et au niveau de base ; X vers l'est, Z vers le sud, Y vers le haut. Un niveau vertical = 1 unité. Écartement entre axes des files de rail = 0,36 unité ; largeur nominale des traverses/ballast = 0,76 ; dessus des rails = 0,10 au-dessus du niveau ; courbe élémentaire à 90° de rayon d'axe 0,50. Ces dimensions sont un choix de kit miniature initial (pas une échelle ferroviaire réelle). P2.03 devra les vérifier sur les maillages ; la longueur maximale des véhicules et les rayons plus généreux seront affinés avec le catalogue et les tests de circulation. Ne pas modifier silencieusement les raccords.

  | Pièce canonique (orientation 0) | Ports ordonnés | Empreinte |
  |---|---|---|
  | Droit | N, S | 1 cellule |
  | Courbe | N, E | 1 cellule |
  | Aiguillage branche est | N, S, E | 1 cellule |
  | Aiguillage branche ouest | N, S, O | 1 cellule |
  | Croisement | N, S, E, O | 1 cellule |
  | Butoir | N | 1 cellule |

  Les ports sont au milieu des bords de cellules, quantifiés en demi-cellules entières (N=(0,-1), E=(1,0), S=(0,1), O=(-1,0)), niveau entier et écartement entier en millièmes de cellule. Orientation 0/1/2/3 = 0/90/180/270 degrés horaires vus du dessus ; rotation 90° (x,z) → (-z,x). Les transformations utilisent des intermédiaires int64 et refusent les empreintes hors int32. Un raccord géométrique exige la même position quantifiée, le même niveau, le même écartement non nul et deux directions sortantes opposées. Le graphe P2.05 vérifiera en plus l'identité distincte des instances, l'unicité de connexion et les routes internes : deux routes indépendantes pour un croisement, choix de branche pour un aiguillage, pas de sortie au butoir. Empreintes multi-cellules supportées ; validation des cellules et ports distincts, du pivot et des bords externes. La collision entre instances et les limites du monde relèvent de P2.06. Aucune trajectoire ni maillage n'est encore créé par cette tâche ; P2.03/P2.04 restent ouverts.

  **Recette réelle :** [track_geometry_test.cpp](tests/unit/track_geometry_test.cpp) : six géométries, toutes rotations, frontières négatives et de zones, empreinte sur deux cellules, refus des ports intérieurs et doublons, pivot absent, orientation invalide, coordonnées extrêmes, raccords opposés sur les quatre côtés, refus de différences d'altitude/écartement/direction/position et boucle fermée de quatre courbes. Deux exécutions réussies GCC 14.2 / Clang 17 en C++23, -Wall -Wextra -Wpedantic -Werror, ASan/UBSan. Build CMake Release Linux avec Raylib officiel précompilé, Xvfb/Mesa logiciel : CTest 12/12, 10 autotests Tree-sitter, 40 fichiers C++ sans violation. Copie locale de recette sans les deux sondes P0 ; nouveaux blobs et CMake vérifiés par SHA contre les fichiers testés. Aucun test Windows/Android/Web effectué. Critère cardinal historique validé ; extension non encore implémentée.

  **Extension requise avant la production du catalogue :**
  - [x] Sous-ensemble cardinal et raccordements entiers historiques, 12/12 CTest Linux.
  - [x] Représenter les poses horizontales hors grille ; orientation canonique sur 32 pas par tour (11,25°), tangentes sortantes compatibles à 180° près (différence de 16 pas). Les angles de 22,5°, 45° et 90° restent des multiples exacts. Ne pas imposer des coordonnées en demi-cellules aux ports obliques.
  - [x] Définir une représentation de pose sérialisable (int64 en millionièmes d'unité), transformations analytiques en double précision et tolérance de 0,0001 unité validée par les tests de géométrie locale. Ne pas accumuler les arrondis à chaque échantillon de trajectoire. Alignement par transformation inverse du port choisi, vérification de tous les ports voisins, connexion explicite, fermeture de boucle contrôlée ; aucune fusion de ports incompatibles ou déformation cachée de pièce. Tester les chaînes longues, boucles de plusieurs rayons, raccords inversés, coordonnées négatives et frontières de zones.
    - Recette : [rail_pose.hpp](src/railway/rail_pose.hpp), [rail_pose_test.cpp](tests/unit/rail_pose_test.cpp). Poses entières à résolution 10^-6, ports en double précision, rotations cardinales exactes, 32 directions, alignement inverse, distance euclidienne maximale 10^-4, égalité d'écartement/niveau et tangentes opposées. Pivots limités à ±1 000 000 unités, coordonnées locales ±128 ; valeurs non finies et débordements refusés. Largeur des traverses V4 (0,60) distincte de la géométrie historique. 1 024 couples de tangentes, 78 boucles à rayons mixtes (13 rayons de départ, 3 angles, 2 sens), plus grand écart à la fermeture 6,82879 × 10^-7 unité. Chaîne de 1 000 pièces obliques près des limites : raccords locaux valides ; aucune garantie de fermeture pour une chaîne arbitrairement longue. Tests négatifs écart, jauge, niveau, direction et débordements. L'alignement ne crée aucune connexion implicite ; contrôle de tous les ports voisins, unicité des connexions et graphe restent en P2.05/P2.06, sérialisation effective en P4.
  - [ ] Conserver le monde par zones ; calculer l'occupation spatiale à partir du volume horizontal réel balayé par les rails et traverses, indexer toutes les zones traversées. Utiliser les cellules comme broad phase, pas comme interdiction automatique de partage d'une cellule ; vérifier les intersections précises et les zones de jonction autorisées en P2.06. Avancement : footprintZones transforme les sommets fournis et retourne toutes les zones candidates de leur enveloppe englobante avec marge. Tests aux frontières positives et négatives, y compris quatre zones. L'indexation effective et la mutation des instances restent à intégrer à World ; enveloppes détaillées à fournir par le catalogue. Prévoir coordonnées relatives à la caméra pour éviter les pertes de précision du rendu float loin de l'origine en P2.07.
  - [ ] Valider géométriquement les dimensions et la capacité de circulation du kit ; la cellule de 1 unité, la jauge de 0,36 et le dessus de rail à 0,10 sont des valeurs initiales ; la largeur nominale des traverses a été révisée de 0,76 à 0,60 pour les prototypes V4 de P2.03b. Abandonner le rayon unique de 0,50 pour le catalogue joueur ; conserver le cas historique comme test. Vérifier les rayons minimaux avec les futures longueurs de véhicules, débattements et entraxes.

- [ ] P2.03 — Créer un catalogue ferroviaire data-driven riche et un kit GLB original, avec géométrie soignée et raccordements vérifiés.

  **Référence fonctionnelle et visuelle :** [catalogue Trixbrix](https://trixbrix.eu/fr/c/track), [aiguillage droit R104](https://trixbrix.eu/fr/p/track/switches-and-crossovers/switches-and-crossovers-r104/right-switch-r104/9951-right-switch-r104), [aiguillage symétrique R40](https://trixbrix.eu/fr/p/track/switches-and-crossovers/wye-switch-r40/9980-wye-switch-r40), [traversée-jonction double R40](https://trixbrix.eu/en/p/track/switches-and-crossovers/double-slip-crossing-r40/9984-double-slip-crossing-r40). Inspiration des familles, proportions générales et principes ferroviaires uniquement ; pas de copie des maillages, logos ou connecteurs propriétaires, ni promesse de compatibilité physique LEGO/Trixbrix. Tous les modèles TinyTracks sont originaux.

  **Catalogue cible et ordre de production (choix TinyTracks, non spécifications du fabricant) :** les noms R24 à R184 sont des classes de rayon ; convention initiale R/16 unités, donc R24=1,5 et R184=11,5 unités, à valider par prototypes avant de figer les exports. Une courbe réversible n'exige pas deux modèles si le placement permet de choisir l'un ou l'autre port de départ.

  | Famille | Première tranche de recette | Complément catalogue cible |
  |---|---|---|
  | Droits | 0,25 / 0,5 / 1 / 2 / 4 unités | Compensateurs calculés et validés, sans étirement arbitraire |
  | Courbes circulaires | R24, R40, R72, R104, R184 × 11,25° / 22,5° / 45° (15 définitions) | R32, R56, R88, R120, R136, R148, R152, R168 aux mêmes angles (24 définitions), soit 39 au total ; 90° par assemblage |
  | Courbes en S | Deux décalages parallèles, par exemple 1 et 2 unités ; tangentes finales parallèles | Variantes à entraxe adapté, compensation |
  | Aiguillages simples | Gauche/droite R40, R72, R104 (6 définitions) | Gauche/droite R24, R56, R120, R148 (8 définitions), soit 14 ; rayon/angle/approche et longueur de sortie validés par prototype |
  | Aiguillages symétriques | Un Y progressif | Variantes de rayon, triples |
  | Croisements | 45° et 90° ; deux routes indépendantes | Croisements de faible angle selon essais |
  | Butoirs | Un modèle standard | Variantes décoratives |
  | Communications | Assemblage de deux aiguillages et d'une liaison, entraxe vérifié | Modules intégrés simples/doubles, traversées-jonctions simples/doubles (P6.08) |

  La première tranche doit fonctionner avant extension ; les 39 courbes et 14 aiguillages simples appartiennent bien au catalogue cible de phase 2. Les modules complexes à plusieurs mécanismes et variantes purement décoratives restent en P6.08/P5. Le nombre de définitions n'impose pas autant de modèles faits manuellement : génération paramétrique à partir de la même définition que la logique. Aucun total de pièces commercialement disponibles n'est revendiqué.

  - [ ] P2.03a — Schéma de catalogue JSON : identifiants stables, familles, clés FR/EN, paramètres en unités documentées, ports et tangentes, routes internes et états, empreinte, pivots, fichier GLB, matériaux, nœuds mobiles, vignettes ; validation des erreurs et références. Source géométrique unique pour générateur et runtime, sans doublons de dimensions codés à la main.
    - [x] Première tranche du contrat JSON : [assets/rail_catalog.json](assets/rail_catalog.json) contient quatre références V4 (droit 2, courbe R72/45°, aiguillages droits R40/45° et R104/22,5°), avec identifiants, noms FR/EN, géométrie analytique, ports, états et routes, empreinte conservatrice, matériaux, nœuds mobiles, chemins GLB/vignettes et unités. [tools/validate_rail_catalog.py](tools/validate_rail_catalog.py) vérifie la cohérence des sorties analytiques, des états, des routes, des chemins et des paramètres ; [tools/test_rail_catalog.py](tools/test_rail_catalog.py) contient onze mutations invalides. Contrôle raccordé au build CMake/CTest, sans GitHub Actions. Les chemins des GLB et vignettes sont des destinations prévues : les fichiers binaires n'existent pas encore dans le dépôt. Le schéma reste partiel : pas de gauche, pas de courbes S/croisements, pas encore de lecture runtime C++ ni de génération 3D pilotée par le JSON ; ne pas cocher P2.03a avant ces intégrations et la recette complète. Les valeurs d'empreinte sont conservatrices et devront être validées contre les maillages. Les tests Python de cette tranche sont à exécuter sur un clone complet après le commit.
    - [x] Liaison initiale générateur/catalogue : [catalog_source.py](art/prototypes/p203/catalog_source.py) charge le JSON après validation et contrôle les positions/tangentes des ports de sortie. [generate.py](art/prototypes/p203/generate.py) parcourt les définitions de droits et courbes sans dimensions de pièces codées en dur, accepte --catalog et --no-render. [animate_turnout.py](art/prototypes/p203/animate_turnout.py) lit rayons, angles, approche, prolongement, longueur directe et cotes des lames/cœur dans la même source pour R40/R104 ; ses sorties restent animées. Les matériaux du catalogue correspondent désormais aux rôles effectivement exportés (rail, tie, chair, frog, blade, lever). Correction d'une erreur de validation : le R40 a une voie directe plus longue que la projection longitudinale de la branche, ce qui est admissible ; exiger une égalité rejetait le modèle validé. Le validateur refuse désormais une voie directe trop courte et des lames incohérentes avec le cœur. Le test négatif a été ajusté et les clés de traduction FR/EN sont contrôlées. Vérification analytique indépendante des quatre sorties sur la copie locale : positions cohérentes à 10^-8 et maillages de référence droit/courbe étanches. **Les nouveaux scripts exacts du commit et la recette complète CMake n'ont pas encore été exécutés** : P2.03a reste ouverte, de même que la validation du passage des roues, les modèles gauches et les empreintes exactes.
    - [x] Tranche de lecture C++ : [rail_catalog.hpp](src/railway/rail_catalog.hpp) décode les quatre références depuis le JSON avec nlohmann/json dans le cœur métier, sans Raylib. Les ports sont représentés en RailPort (jauge, orientation et coordonnées hors grille), les routes/états et les empreintes sont conservés, et les chemins GLB/vignettes sont contrôlés contre les traversées de répertoires. Le parseur recalcule les positions et tangentes des ports de sortie à partir des dimensions analytiques, y compris les deux itinéraires d'aiguillage. [rail_catalog_test.cpp](tests/unit/rail_catalog_test.cpp) est raccordé à CTest : lecture du vrai fichier et sept mutations négatives (chemin, orientation, route, états, identifiant, empreinte et géométrie). **Non encore compilé ni exécuté sur cette révision** : ne pas considérer le test comme réussi. La validation Python reste la barrière stricte du schéma complet ; le parseur C++ valide un sous-ensemble opérationnel et ne doit pas être présenté comme un substitut à celle-ci. Le chargement effectif dans World, l'indexation des connexions et le rendu des GLB par identifiant restent à réaliser.
    - [x] Séparation des assets d'aiguillage : `model` désigne désormais la pose directe statique, `diverging_model` la pose déviée statique et `animated_model` le GLB contenant les deux animations. Le chargeur `RaylibModel` existant refuse explicitement les GLB contenant des animations ; le catalogue pointait auparavant sur ces fichiers incompatibles. Contrat et tests Python/C++ mis à jour pour empêcher de confondre les chemins. Contrôle réel sur l'archive `TinyTracks-rails-V4.zip` : six GLB statiques conformes au sous-ensemble de métadonnées du chargeur, deux GLB animés refusés comme prévu ; commande `python tools/verify_glb.py TinyTracks-rails-V4.zip`. Cela ne constitue **pas** un test de chargement GPU Raylib sur cette révision, ni une validation des animations par le moteur. Les GLB ne sont pas encore déposés dans `assets/models/`, les modèles animés demandent un contrôleur distinct et les tests C++ de cette modification restent à exécuter. Ne pas clôturer P2.03a.
    - [x] Recette graphique locale des GLB V4 (1er décembre 2026) : extraction des huit fichiers depuis `TinyTracks-rails-V4.zip`, contrôle du conteneur GLB 2.0 et de la présence des deux animations dans les deux fichiers dédiés. Compilation autonome de `raylib_model.cpp` réel du projet avec Raylib 6.0 précompilé, GCC C++23, puis exécution GPU Mesa/Xvfb : **6/6 GLB statiques chargés par `RaylibModel::load`**, deux fichiers d'aiguillage de 12 maillages par état et les droits/courbes de trois maillages. Le test ne prouve pas encore la lecture d'animation dans le runtime. Les huit GLB sont fournis dans l'archive `TinyTracks-assets-ready.zip` et peuvent être installés via `tools/install_rail_models.py` ; les binaires ne sont **pas** versionnés sur GitHub à ce stade. Le chargeur est fonctionnel mais la scène de jeu affiche encore des rails provisoires codés en dur, pas les modèles du catalogue. Ne pas clôturer P2.03a ni P2.07 sur cette seule recette.
  - [ ] P2.03b — Générateur original paramétrique (art/, exports assets/models/) : droit de référence, courbe de référence et aiguillage droit/gauche de référence. Avant génération en série, produire de véritables captures 3D rapprochées, de dessus et obliques, en résolution élevée avec anticrénelage ; revue du propriétaire sur la silhouette, proportions et finition. Aucune image générée/maquette 2D ne vaut recette d'un maillage. Retour du propriétaire sur le prototype R104 : corriger le trou visible au cœur de l'aiguillage, conserver seulement les lacunes fonctionnelles, reprendre les traverses et les contre-rails si nécessaire. Montrer les deux positions et une animation réelle du même modèle GLB, pas une interpolation d'images. Nouvelle revue avant production en série.
    - [x] Générateur original des trois références, droit de 2 unités, courbe R72/45°, aiguillage droit R104/22,5°, versionné dans [art/prototypes/p203](art/prototypes/p203). Les dimensions sont encore celles du prototype ; P2.02 et P2.03a restent ouverts.
    - [x] Révision du R104 : cœur construit par union des deux enveloppes de champignon puis soustraction de deux ornières de 0,018 unité, support inférieur commun, contre-rails et traverses conservés. Rails extérieurs fixes, deux lames effilées déformables autour de leur talon, tringle et levier ; quatre nœuds mobiles et deux clips GLB de 250 ms, cinq clés par clip. Les deux poses contiennent 9 816 triangles chacune. Vérification des maillages fermés et de leur orientation, topologie identique entre poses ; lecture indépendante des accessors GLB vérifie que les deltas de positions reconstituent la seconde pose, les quatre cibles mobiles et les temps des clips. Le grand trou visible a disparu dans les captures ; la largeur d'ornière est un choix de prototype, pas une validation du passage des boudins. La rotation du levier est approximée par interpolation des sommets entre poses. Pas encore de test de jeu avec roues ni d'acceptation artistique du propriétaire.
    - [x] Linux : chargement des deux poses par le chargeur RaylibModelLoader existant, 9 816 triangles chacun, puis [recette graphique indépendante](tests/integration/turnout_probe.cpp) avec interpolation réelle des positions et normales des quatre maillages mobiles et mise à jour des buffers GPU. Neuf captures en aller-retour, cinq poses successives distinctes et pixels identiques au retour aux mêmes poses. Mode interactif de démonstration disponible par la touche espace (non recetté manuellement). Build CMake Release/GCC 14.2 avec Raylib officiel précompilé, Xvfb/Mesa logiciel : CTest 13/13 avec option TINYTRACKS_TURNOUT_REFERENCE_DIR, 41 sources C++ de la copie locale sans les deux sondes P0, zéro violation, 10 autotests Tree-sitter. Contrôle SHA des fichiers de code versionnés. Aperçus VTK éclairés et captures Raylib/GIF disponibles en conversation ; les exports GLB de référence ne sont pas encore versionnés, ils sont reproductibles depuis les scripts. Le GLB animé n'est pas directement pris en charge par le chargeur actuel ; la recette utilise deux poses statiques de même topologie et l'interpolation des sommets. L'intégration au renderer du jeu, le lien avec l'horloge fixe et le graphe, la validation des roues, la variante gauche et les autres plateformes restent à faire.
    - [x] Correction V4 suite au retour du propriétaire sur les traverses (référence visuelle : aiguillage R40 Trixbrix). Abandon de la disposition uniformément oblique des traverses communes : portion horizontale perpendiculaire à la voie directe et portion radiale perpendiculaire à la branche, réunies par une jonction locale sans superposition. Séparation précoce en deux rangées, découpe des extrémités si nécessaire, attaches aux intersections des axes de rail avec les traverses. Comparaison visuelle des rendus de dessus et obliques avec la référence fournie ; deux itérations rejetées par auto-contrôle avant la version V4. Largeur nominale de traverse révisée à 0,60 unité, épaisseur longitudinale 0,125 et espacement cible 0,28 ; jauge 0,36 et hauteur de rail 0,10 inchangées. Ces valeurs sont provisoires et communes aux quatre références régénérées ; le contrat cardinal historique de P2.02 n'est pas encore adapté. L'ancien générateur d'aiguillage est retiré de generate.py afin d'éviter de reproduire la géométrie erronée.
    - [x] Deux références droites animées : R40 de rayon 2,5, angle 45°, voie principale de longueur 2,65, 7 600 triangles par pose ; R104 de rayon 6,5, angle 22,5°, ports inchangés par rapport à la V2, 8 032 triangles par pose. Même générateur, quatre maillages mobiles et clips de 250 ms conservés. Le droit de 2 unités et la courbe R72/45° ont également été régénérés (1 544 et 4 404 triangles).
    - [x] Auto-contrôles lors de chaque génération : enveloppes planes sans chevauchement de traverses, appui aux intersections des rails, horizontalité exacte de la portion droite des traverses communes aux trois abscisses de contrôle, espacement des stations compris entre 0,15 et 0,40 unité, présence de la traverse terminale, maillages fermés et orientés, topologie identique entre poses, quatre maillages réellement mobiles. Deux sondes graphiques Raylib indépendantes R40/R104 : PASS sur les neuf poses de transition et leur retour. CTest Linux 13/13, avec R104 V4. Recette sur la copie locale de phases 1/2 ; les trois sources versionnées ont les empreintes des scripts exécutés. Aperçus VTK issus des GLB et archive complète des exports disponibles dans la conversation, binaires non committés.
    - [x] Revue visuelle V4 validée par le propriétaire le 1er décembre 2026 (« Parfait »).
    - [ ] Validation du franchissement géométrique des deux routes par les roues. Les corrections V4 ont été inspectées et testées par l'agent, sans nouvelle demande de validation intermédiaire. Ne pas générer le catalogue complet avant cette recette ; le résultat n'est pas une reproduction exacte du produit Trixbrix.
  - [ ] P2.03c — Produire la première tranche et les extensions des courbes/droits/S/compensateurs ; section de rail cohérente, double file de rails à jauge constante, traverses distinctes régulièrement espacées selon longueur d'arc, ballast éventuel indépendant ou variante, patins/attaches stylisés, biseaux, normales cohérentes et courbes sans facettes perceptibles à la distance de jeu prévue. Budget de maillage mesuré et ajusté après prototypes ; mutualiser matériaux et géométries, pas de simplification destructrice de la silhouette.
  - [ ] P2.03d — Produire aiguillages, Y, croisements et butoirs : voie principale droite et déviation progressive tangente, longueur adaptée au rayon, traverses élargies et adaptées à la divergence, lames effilées et mobiles en nœuds séparés avec pivots, cœur, lacunes et contre-rails crédibles, tringle et levier en nœuds animables, deux états visuels cohérents avec les routes logiques, conformément au contrat commun. Le chargeur et le renderer doivent conserver les transformations et noms des nœuds mobiles, ou charger des sous-modèles statiques distincts par mécanisme ; ne pas aplatir les pièces mobiles dans un seul maillage fixe. Démontrer les deux sens de bascule, avec captures des états et de la transition. Les deux lames doivent être réellement mobiles, pas un simple changement de couleur. Aucun T à 90°, simple intersection de deux rubans ou superposition incohérente de rails comme modèle final. Vérifier la jauge, la tangence et l'écart de voie aux sorties ; pas d'animation qui change les ports.
  - [ ] P2.03e — Générer et contrôler les GLB, vignettes et catalogue complet : dimensions, extrémités des deux files, tangentes, profils de rail, normales, absence de trous/collisions visuelles indésirables, limites, triangles, chargement Raylib, assemblages avec zoom rapproché et circulation de contrôle après P2.04/P3. Captures Raylib réelles, conserver rapports et commandes reproductibles. Ne pas cocher sur la seule présence du fichier. Modèles soignés dès cette phase, finitions artistiques et éclairage en phase 5.
- [ ] P2.04 — Implémenter trajectoires analytiques droites, arcs multi-rayons/multi-angles et compositions tangentes (S, aiguillages), longueur d'arc, évaluation position/tangente selon distance → tests de continuité, vitesse constante, sens inverse et correspondance aux ports/maillages du catalogue.
- [ ] P2.05 — Construire graphe de voies avec raccords de ports obliques explicites, connexions/déconnexions et invalidation locale → tests de boucle multi-rayons, voie ouverte, croisement à routes indépendantes et bifurcations selon états d'aiguillage. Définir les routes conditionnelles et la machine d'états Stable/Switching ; tester le verrouillage pendant la bascule et la publication atomique à la fin, indépendamment du rendu.
- [ ] P2.06 — Implémenter empreintes géométriques multi-zones, collision de placement (index spatial puis test précis), alignement et aimantation par port choisi, y compris hors grille → rejeter pièces incompatibles sans modifier l'état, fermer des circuits sans masquer un écart excessif.
- [ ] P2.07 — Réaliser terrain de base, grille et rendu des rails → circuit affiché sous tous angles caméra.
- [ ] P2.08 — Créer palette de pièces localisée par familles, filtres rayon/angle/longueur, vignettes 3D, aperçu translucide, pose/rotation/suppression et choix du port d'accroche → circuits variés construits à la souris et au tactile sans parcourir une liste plate de dizaines de pièces.
- [ ] P2.09 — Créer sélection et déplacement d'une pièce par commande transactionnelle → pas de graphe incohérent après échec.
- [ ] P2.10 — Implémenter undo/redo et invalidation de la pile après nouvelle commande → tests de séquences et répétitions.
- [ ] P2.11 — Créer scènes de recette : ovales concentriques multi-rayons, bifurcations progressives, S et voies parallèles avec communication, huit avec croisement, voie de garage → fermeture, continuité géométrique et graphe vérifiés.
- [ ] P2.12 — Ajouter retours de placement valides/invalides, petit pop et son initial → pose lisible et satisfaisante, désactivable.

**Recette locale de l'extension P2.02 :** GCC et Clang C++23, -Wall -Wextra -Wpedantic -Werror, ASan/UBSan : deux exécutions réussies. CMake Release Linux, Raylib officiel précompilé, Xvfb/Mesa logiciel : CTest 14/14, 43 sources C++ et zéro violation documentaire (10 autotests Tree-sitter). Copie locale sans les deux sondes P0 ; empreintes des fichiers versionnés identiques aux sources testées. P2.02 reste ouverte pour l'intégration effective au monde et les dimensions/essais mécaniques. P2.03a reste à réaliser.

**Recette P2 :** construire librement un ovale puis une bifurcation sur chacune des quatre cibles ; modifier et annuler sans casser la topologie.

### Phase 3 — Train et aiguillages

- [ ] P3.01 — Créer modèle de locomotive, catalogue et état logique du train → instanciation valide uniquement sur voie.
- [ ] P3.02 — Implémenter progression en distance et franchissement de port → tests à vitesse fixe et passage de plusieurs pièces dans un tick.
- [ ] P3.03 — Gérer accélération, freinage, arrêt, marche arrière et extrémités libres/butoirs → aucun franchissement illégal ni valeur non finie.
- [ ] P3.04 — Calculer pose 3D suivant la tangente, interpolation visuelle et animation des roues → virages fluides sans saut.
- [ ] P3.05 — Créer panneau de contrôle : sélection, vitesse, stop/start, sens, couleur, phares, sifflet → commandes localisées sur souris/tactile.
- [ ] P3.06 — Raccorder la machine d'états P2.05 à la simulation et aux commandes clic/toucher ; animer lames, tringle et levier sur les ticks logiques (0,25 s par défaut), son de verrouillage et indicateur visible → train emprunte uniquement la route stable choisie dans les deux sens de circulation ; aucune traversée d'un mécanisme en transition. Recette réelle des deux sens de bascule, pause/reprise et indépendance du framerate.
- [ ] P3.07 — Empêcher modification/suppression d'un rail occupé, basculement sous train ou réservation et engagement pendant la transition ; tenir compte de la distance d'arrêt des véhicules en approche, refuser les commandes concurrentes et donner un retour localisé → invariants vérifiés par tests, y compris marche arrière et demande répétée.
- [ ] P3.08 — Ajouter pause globale, retrait du train et remise en place → état cohérent après reprise.
- [ ] P3.09 — Ajouter sons de roulement et moteur, fumée basique et phares → comportement lié à la vitesse et paramètres audio.
- [ ] P3.10 — Tester circuits longs, plusieurs tours, marche arrière et aiguillages successifs → simulation stable et déterministe à entrées identiques sur une même configuration.

**Recette P3 :** un train roule sur une boucle, passe une bifurcation manuelle, s'arrête puis recule ; même gameplay sur les quatre cibles.

### Phase 4 — MVP sauvegardable, décoration et ambiance de base

- [ ] P4.01 — Définir format JSON versionné et DTO de monde/paramètres → schéma et exemples documentés.
- [ ] P4.02 — Sérialiser et reconstruire terrain, rails, aiguillages (état, cible, phase et ticks restants), train, décor, caméra et ambiance → test round-trip métier, y compris sauvegarde pendant une bascule et reconstruction des verrouillages sans handles graphiques.
- [ ] P4.03 — Implémenter stockage natif sécurisé, fichiers temporaires et récupération → test interruption/corruption.
- [ ] P4.04 — Implémenter stockage Web IDBFS, initialisation et synchronisation asynchrones → sauvegarde persistant après rechargement réel.
- [ ] P4.05 — Ajouter écran créer/ouvrir/renommer/sauvegarder/supprimer et autosave → messages localisés, confirmation de suppression et sauvegarde précédente.
- [ ] P4.06 — Ajouter catalogue et placement des premiers décors (sapin, arbre, maison, gare, lampadaire, clôture, rocher, banc) → sélection et rotation utilisables.
- [ ] P4.07 — Implémenter horloge d'ambiance, heure manuelle et cycle jour/nuit réglable → transition continue, indépendante des trains.
- [ ] P4.08 — Créer éclairage directionnel/ambiant, fenêtre et lampadaire émissifs, phare → scène nocturne lisible sur toutes cibles.
- [ ] P4.09 — Ajouter pluie et neige de base avec intensité et pause → effets bornés, pas d'impact gameplay.
- [ ] P4.10 — Ajouter paramètres volume, langue, qualité, réduction d'effets, aide commandes → persistance et changement de langue en direct.
- [ ] P4.11 — Créer monde exemple et tutoriel de premier circuit → nouvel utilisateur peut lancer un train sans aide externe.
- [ ] P4.12 — Recette complète MVP (création, conduite, nuit, pluie/neige, sauvegarde, réouverture) sur quatre cibles → anomalies bloquantes corrigées.

**Jalon MVP :** un vrai jeu autonome utilisable, avec circuit éditable, un train, aiguillages, décors, ambiance et sauvegarde. Aucun besoin d'attendre les fonctionnalités V1 pour jouer.

### Phase 5 — Identité visuelle toy-like, Noël et finition zen

Peut avancer partiellement en parallèle de P3/P4 sur les assets, mais l'intégration dépend du MVP.

- [ ] P5.01 — Finaliser charte artistique et conventions Blender/GLB : unités, pivots, palette, budgets polygonaux et matériaux → kit cohérent.
- [ ] P5.02 — Finaliser les rails originaux déjà soignés en P2.03 et les locomotives toy-like arrondies, variantes de couleur/matériaux → contrôle géométrie/ports inchangé ; valider éclairage, chanfreins et lisibilité des aiguillages.
- [ ] P5.03 — Finaliser maisons, arbres, mobilier, mini-gare, routes et eau → catalogue visuel cohérent.
- [ ] P5.04 — Modéliser décor de Noël : sapins, cadeaux, bonhommes, couronnes, étoiles, toits enneigés, locomotive festive → assets licenciés et catalogués.
- [ ] P5.05 — Créer système de points lumineux et guirlandes attachables aux supports, couleurs/intensité/modes → état sauvegardable et effet doux.
- [ ] P5.06 — Ajouter halos, ombres de contact et bloom facultatif ; shadow map si budget validé → comparatifs visuels et profil bas fonctionnel.
- [ ] P5.07 — Ajouter brouillard, transitions météo, neige de surface simplifiée, flaques et vent décoratif → effets cohérents, désactivables.
- [ ] P5.08 — Affiner animations juicy : rebond de pose, surbrillance, mouvement synchronisé des lames/tringle/levier déjà fonctionnel en MVP, fumée, roues, fenêtres et retour sonore ; lanterne facultative → pas d'effet sur les ports, les routes ni le temps logique de bascule.
- [ ] P5.09 — Composer ambiance sonore et mixage train/effets/météo/musique, volumes séparés → pas de saturation, pause/reprise correcte.
- [ ] P5.10 — Ajouter mode zen sans UI et capture d'écran, commandes d'heure/météo accessibles → contemplation sans gêne et sortie évidente.
- [ ] P5.11 — Recette artistique sur jour, crépuscule, nuit, pluie et neige avec profils bas/haut → lisibilité et cohérence visuelle, comparaison rapprochée des rails et silhouettes sans aliasing gênant.

- [ ] P5.12 — Automatiser localement la production et la validation du catalogue 3D original (scripts, GLB, pivots, raccords, triangles, aperçus) → reconstruction documentée et assets testés dans le jeu.

### Phase 6 — V1 ferroviaire et construction enrichie

- [ ] P6.01 — Implémenter composition de rame et distance d'attelage → wagons suivent courbes et branches via historique.
- [ ] P6.02 — Gérer marche arrière avec rame et occupation de tous véhicules → tests de transitions et retrait sûr.
- [ ] P6.03 — Autoriser plusieurs trains et commandes individuelles → deux trains circulent sur voies séparées.
- [ ] P6.04 — Implémenter zones de conflit, réservations, distance de freinage et arbitrage déterministe → trains s'arrêtent avant conflit, y compris au croisement.
- [ ] P6.05 — Étendre les verrouillages de bascule et d'édition aux réservations multi-trains et aux rames complètes → aucune entrée pendant la transition, tests de libération après dernier wagon et demandes concurrentes.
- [ ] P6.06 — Ajouter signaux, affichage de blocage et gestion sûre des interblocages → rouge/vert doublé d'un indicateur non colorimétrique.
- [ ] P6.07 — Ajouter gares, arrêt réglable, passages à niveau et cloches → animations et événements synchronisés.
- [ ] P6.08 — Étendre le catalogue avec aiguillages triples, communications simples/doubles intégrées, traversées-jonctions simples/doubles et variantes d'entraxe → tests de ports, états, routes et conflits valides ; ne pas reporter les courbes multi-rayons et aiguillages simples de P2.03.
- [ ] P6.09 — Ajouter altitude, ponts, rampes et tunnels → raccords continus, pentes autorisées, picking correct et absence de conflit entre niveaux distincts.
- [ ] P6.10 — Ajouter pinceaux de terrain et chemins, extension par zones → pas de suppression implicite de voies.
- [ ] P6.11 — Ajouter pose en série, duplication et sélection multiple avec undo/redo → opérations transactionnelles testées.
- [ ] P6.12 — Ajouter variantes de locomotives/wagons dont express de Noël et wagons cadeaux → modèles, couleurs, sons et catalogue localisés.
- [ ] P6.13 — Ajouter caméra de suivi d'un train et transition retour caméra libre → aucun conflit avec édition.
- [ ] P6.14 — Ajouter export/import portable des circuits (dialogues natifs, Android document picker, Web téléchargement/upload) → même fichier utilisable sur les quatre cibles.
- [ ] P6.15 — Mettre à jour schéma, migrations et fixtures complexes → réouverture correcte des sauvegardes MVP compatibles.

**Recette P6 :** un circuit avec pont, deux trains, aiguillages, gare et passage à niveau fonctionne sans collision non gérée ; une sauvegarde créée sur PC est ouverte dans le navigateur et sur Android.

### Phase 7 — Optimisation, recette et distribution V1

- [ ] P7.01 — Créer instrumentation frame time CPU/GPU, nombre de draw calls, mémoire, particules et temps de simulation → mesures exploitables.
- [ ] P7.02 — Mesurer scène de référence sur les appareils/navigateurs retenus → rapport FPS, percentiles de temps de frame, mémoire et taille de build.
- [ ] P7.03 — Optimiser par zones, culling, regroupement et instancing si pertinent → gains mesurés sans régression de rendu.
- [ ] P7.04 — Finaliser profils graphique bas/normal/haut et réduction automatique facultative ; tester MSAA 4x, FXAA et résolution native/haute densité selon les capacités de chaque backend → niveau bas reste lisible et contrôlable, contours propres sur les autres profils sans surcoût excessif.
- [ ] P7.05 — Tester stress des trains, graphes et historiques, éditions et sauvegardes longues → limites explicites, pas de fuite anormale.
- [ ] P7.06 — Tester DPI, redimensionnement, clavier AZERTY/QWERTY, gestes, reprise Android et Web, perte de contexte → rapports de recette.
- [ ] P7.07 — Tester localisation en/fr et pseudo-locale sur toutes les tailles d'écran → pas de texte coupé, clé visible ou caractère manquant.
- [ ] P7.08 — Ajouter cache PWA et versionnement des ressources Web → jeu utilisable hors ligne après chargement/cache réussi, gestion des mises à jour.
- [ ] P7.09 — Préparer packaging Windows ZIP, Linux archive/AppImage, Android APK/AAB, Web statique → installation/lancement testés ; signature de publication si applicable.
- [ ] P7.10 — Auditer licences, dépendances, manifestes, sauvegardes, import malformé et permissions → aucune ressource sans origine ni secret commité.
- [ ] P7.11 — Finaliser README, captures, manuel court, aide locale, changelog et procédure de release → documentation exploitable.
- [ ] P7.12 — Recette finale, correction des bugs bloquants, tag et release V1 → résultats vérifiés et limitations restantes documentées.

### Phase 8 — Évolutions facultatives

- [ ] P8.01 — Automatisation légère d'itinéraires, aiguillages et arrêts → comportement prévisible et désactivable.
- [ ] P8.02 — Caméra au ras du sol/embarquée et mode cinématique → même monde 3D, aucune logique parallèle.
- [ ] P8.03 — Relief, davantage de thèmes saisonniers et packs de décor → catalogue extensible.
- [ ] P8.04 — Défis créatifs non obligatoires et exemples supplémentaires → bac à sable intégralement accessible sans défi.
- [ ] P8.05 — Langues supplémentaires et, si nécessaire, shaping et RTL → tests de rendu, formats et interactions.
- [ ] P8.06 — Évaluer partage communautaire de circuits ou mode bureau Windows animé comme produits/extensions distincts → décision séparée, aucun impact obligatoire sur le sandbox multiplateforme.

## 8. Recette transverse minimale

| Cas | Attendu |
|---|---|
| Circuit ovale | Fermeture exacte des ports ; 100 tours sans sortie de voie ni saut. |
| Aiguillage et croisement | Branche conforme à l'état stable actif, lames/tringle/levier animés dans les deux sens, aucune entrée pendant la transition, basculement refusé si occupation/réservation/approche dangereuse ; croisement non connecté transversalement. |
| Marche arrière | Vitesse et direction cohérentes, arrêt aux extrémités. |
| Édition/undo | Graphe, occupation et positions restaurés ; refus si rail occupé. |
| Rames multiples (V1) | Aucun chevauchement en zone de conflit ; arrêt sûr et réservation libérée après dernier wagon. |
| Pont (V1) | Deux trains à niveaux séparés sans faux conflit. |
| Caméra | Pan/zoom/orbite, sélection et recentrage fiables aux inclinaisons autorisées. |
| Toucher | Navigation et construction sans déclenchement accidentel. |
| Ambiance | Jour/nuit continu, météo modulable, lumières nocturnes, mode zen sans effet gênant. |
| Sauvegarde | Round-trip, rechargement Web, import portable, fichier corrompu rejeté sans perte du monde courant. |
| Langue | Changement en direct, accents, paramètres et pluriels corrects ; aucun texte brut oublié. |
| Cycle de vie | Pause/reprise sans rattrapage excessif, ressources restaurées si nécessaire. |
| Performance | Mesures par cible et profil, comparaison avec budgets définis P0 ; résultats publiés, écarts explicités. |

## 9. Risques et décisions encore ouvertes

| Risque ou choix | Traitement |
|---|---|
| Compatibilité Raylib 6 WebGL2/Android | P0 bloquante ; prouver scène réelle, épingler backend et version ; éviter les fonctionnalités non portables. |
| Disponibilité des fonctionnalités C++26 selon la chaîne | C++23 commun, nouvelles fonctionnalités évaluées sur les quatre chaînes avant leur utilisation (P0.03). |
| Qualité du rendu toy-like | Prototype artistique avant production massive ; charte, modèles et matériaux cohérents. |
| Coût GPU des ombres/guirlandes | Lumières émissives et ombres simples, profil bas, bloom réduit, mesure précoce. |
| Géométrie des aiguillages et rames | Données logiques distinctes des modèles, tests de ports, tangentes et historique de route. |
| Perte de sauvegarde Web | Confirmation après sync, export de secours, gestion quota, tests de rechargement. |
| UI tactile/localisation | Widgets communs dès P1, pseudo-locale, gestes explicites, essais sur matériel réel. |
| Explosion du périmètre | MVP un train et terrain plat ; ponts, rames multiples et automatisation après validation du socle. |
| Licence et distribution | Licence à choisir par le propriétaire ; assets libres ou originaux ; signature Android et politique de distribution à décider avant release. |

Choix proposés mais non définitifs : orthographique par défaut, commandes souris, orientation Android paysage initiale, objectifs de taille de scène et profils graphiques. Le standard commun et les versions de référence des chaînes C++ sont consignés en P0.03. Les arbitrages issus des prototypes seront inscrits dans les décisions d'architecture.

## 10. Première étape concrète

Démarrer P0.01 à P0.07 : une scène 3D minimaliste commune contenant un plateau, un rail et un cube-locomotive, une caméra manipulable, une chaîne localisée en français et anglais, un son et une opération de sauvegarde simple. Compiler et exécuter la même application sur les quatre cibles. Ne commencer le graphe ferroviaire qu'après validation de ce socle.

Le but du projet n'est pas de fabriquer un moteur généraliste : c'est de livrer TinyTracks, un petit monde de trains que l'on a envie de construire, de piloter et de regarder vivre.
