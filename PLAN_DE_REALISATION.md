# TinyTracks — Plan de réalisation simplifié

> Décision du 1er décembre 2026 : priorité au jeu jouable sous Linux, avant les optimisations, l'exhaustivité du catalogue et les portages.
> Le [plan historique figé](https://github.com/Karlos-fr/tinytracks/blob/35a414e2d7793a13e627855d305451f96ec03d52/PLAN_DE_REALISATION.md) conserve toutes les décisions et preuves de recette antérieures.

## 1. Vision et périmètre

Un petit bac à sable de trains miniatures en 3D, chaleureux et relaxant. Construire un circuit à la souris, faire rouler une locomotive, basculer les aiguillages et contempler le décor. Pas d'économie, de serveur ni de simulation ferroviaire professionnelle.

La qualité des modèles V4 reste un objectif : traverses qui suivent les courbes, cœur d'aiguillage soigné, mécanisme réellement animé. Simplifier le logiciel ne signifie pas dégrader le rendu.

## 2. Architecture minimale

- C++23, Raylib, CMake, Linux natif ; réutiliser caméra, menu FR/EN, chargeur GLB, cache et services. Windows, Android et WebAssembly restent des portages futurs.
- Plateau plat borné, initialement 128 × 128 unités centrées sur l'origine, 512 rails maximum pour la première recette ; limites provisoires ajustables. Aucun monde infini, découpage dynamique, index multi-zones ou streaming sur le chemin critique.
- Une liste de pièces posées avec identifiant stable, type du catalogue, position et orientation. Réutiliser les identifiants et transformations déjà éprouvés plutôt que les réécrire. Un seul catalogue JSON partagé avec le générateur. Pas de seconde représentation persistante.
- Deux ou trois ports et une ou deux routes par pièce du premier kit. Recherche linéaire des ports voisins ; connexions réciproques et exclusives. Aimantation oblique, jauge et tolérances existantes. Refuser les doublons et chevauchements manifestes ; une boîte englobante ne constitue pas un test de collision précis.
- Une locomotive suit une droite, un arc ou une composition tangente, à vitesse exprimée en unités/s ; marche arrière, arrêt en bout de voie et choix de branche. Pas de moteur physique généraliste, réservations complexes, déterminisme interplateforme ou validation mécanique exhaustive avant le premier train.
- Réutiliser le pas de temps et le cache GPU existants. Optimiser sur des mesures, pas par anticipation.
- AGENTS.md reste applicable sans dérogation : documentation française, contrôle documentaire, tests locaux, aucun GitHub Actions, sauvegardes validées quand elles seront développées, cases cochées après recette réelle, assets intégrés au build sans ZIP.

## 3. Reprise des travaux existants

| Composant | Décision |
|---|---|
| Application, caméra, menu FR/EN, renderer, cache GLB | Conserver ; diorama statique navigable déjà disponible |
| Phases 0 et 1 historiques | P0 clôturée ; P1 Linux 11/14, P1.01, P1.03 et P1.13 ouvertes. Conserver les preuves, terminer les contrôles au jalon Linux |
| Monde par zones (src/world/) | Geler ; non raccordé à la scène. Remplacer son rôle dans l'éditeur par une liste plate ; retirer le code inutile seulement après intégration et recette |
| Géométrie cardinale (track_geometry.hpp) | Conserver les régressions ; ne pas créer un second catalogue joueur |
| Poses et raccords obliques (rail_pose.hpp) | Réutiliser les transformations et l'alignement déjà testés ; ne pas étendre footprintZones |
| Catalogue JSON et lecteur C++ | Conserver les quatre références V4 : droit 2, courbe R72/45°, aiguillages droits R40/R104 |
| Générateurs art/prototypes/p203/ | Conserver ; intégrer les exports réels au jeu, sans refaire les modèles validés |
| Plateformes non Linux | Conserver le code et reporter la recette et les nouveaux développements |

Les patchs non poussés d'index multi-zones ne sont plus prioritaires. La correction indépendante des empreintes V4 peut être reprise si utile. Aucun ancien test n'est supprimé pour masquer un défaut.

## 4. Backlog actif

### Phase 1 — Socle jouable Linux

Le socle existe ; pas de réécriture.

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
- [ ] P2.E — Ajouter seulement les variantes indispensables constatées en jouant : droit court, courbe symétrique, aiguillage gauche (miroir vérifié), butoir si nécessaire. Pas de génération industrielle préalable.

Jalon : construire un circuit fermé et une dérivation à la souris dans le vrai jeu Linux.

### Phase 3 — Faire rouler le train

- [ ] P3.A — Position, tangente et longueur sur les routes du petit kit : droite, arc, composition d'aiguillage. Continuité et sens inverse vérifiés.
- [ ] P3.B — Une locomotive visible, posée sur une voie, démarrage/arrêt, vitesse et marche arrière ; suit la route et s'arrête aux extrémités libres.
- [ ] P3.C — Clic sur aiguillage, deux états stables et transition animée des lames, tringle et levier ; refuser la bascule sous la locomotive et l'entrée pendant la transition. Vérifier les deux sens et les deux branches dans le jeu.
- [ ] P3.D — Circuit de démonstration accessible ; cinq minutes de circulation continue, deux branches, marche arrière et extrémité ouverte. Premier wagon seulement après fonctionnement de la locomotive.

**Jalon prioritaire : premier jeu réellement jouable**, avec captures réelles et recette Linux.

### Phase 4 — Sauvegarde et décoration

- [ ] P4.A — Sauvegarde/chargement JSON versionné, validation et reconstruction des connexions ; refus des données invalides sans détruire la partie en cours.
- [ ] P4.B — Annuler/rétablir poses et suppressions ; déplacement simple.
- [ ] P4.C — Décors originaux, arbres, maisons, gares, tunnels/ponts décoratifs si utiles ; terrain et palette.

### Phase 5 — Ambiance et finition

- [ ] P5.A — Éclairage chaleureux, cycle jour/nuit, pluie/neige simples, mode contemplation.
- [ ] P5.B — Sons de train, de pose et de bascule, ambiance facultative et réglages.
- [ ] P5.C — Modèles et UI soignés, variantes de locomotives, wagons, décorations saisonnières et guirlandes.

### Phase 6 — Distribution et évolutions

- [ ] P6.A — Recette Linux complète, mesures sur circuits réels, optimisation des seuls goulots constatés, paquet distribuable avec assets.
- [ ] P6.B — Porter vers Windows, Android et WebAssembly ; recetter séparément.
- [ ] P6.C — Étendre selon les besoins : catalogue multi-rayons, S, croisements, communications, ponts et rampes fonctionnels, plusieurs trains, signalisation et automatismes. Index spatial uniquement si les mesures l'exigent.

## 5. Recette et traçabilité

Une tâche à la fois, avec résultat concret. Contrôle AGENTS.md, tests métier, build local disponible, recette Linux de l'interaction réelle lorsque graphique, puis commit et mise à jour du backlog. Les preuves isolées historiques ne valident pas l'intégration. Aucune nouvelle tâche n'est cochée par ce recadrage.

Correspondance historique : P2.01/P2.02/P2.05/P2.06 → P2.A/C/D ; P2.03/P2.07 → P2.B/E ; P2.08/P2.11/P2.12 → P2.C/D et P5.B ; P2.04 et ancienne phase 3 → nouvelle phase 3 ; P2.09/P2.10 et ancienne phase 4 → nouvelle phase 4 ; anciennes phases 5 à 8 → nouvelles phases 5 et 6. Les éléments reportés ne sont ni cochés ni perdus.

La prochaine étape est l'ajout ciblé des variantes indispensables de P2.E. La recette des portages reste prévue en P6.B.
