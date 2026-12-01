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

- [ ] P1.A — Build Linux depuis un checkout complet et tests existants ; terminer les contrôles P1.01/P1.03/P1.13. Documenter les blocages réels.
**Recette P1.A du 1er décembre 2026 :** archive GitHub complète du commit [`4129378`](https://github.com/Karlos-fr/tinytracks/commit/41293781872827cb7d3add4c7e34ff987a9ce379), 116 fichiers ; `git write-tree` reproduit exactement l'arbre `fe74e2fd851e801c6c3d970e6b7a50e7da718169`. Build Release Linux GCC 14.2 avec Raylib 6.0 officiel précompilé, JSON 3.12.0, Catch2 3.8.1 et génération effective des deux GLB P0.08. Contrôle documentaire : 47 sources, 0 violation, 10/10 auto-tests. CTest : **18/18**, y compris UI Xvfb depuis deux répertoires et cache GPU. Les deux GLB correspondent aux SHA-256 historiques. Le clone direct par HTTPS reste impossible dans le conteneur (DNS), mais l'intégralité des sources GitHub a été vérifiée et compilée hors ligne. Les configurations `TINYTRACKS_FORMAT_CHECK=ON` et `TINYTRACKS_CLANG_TIDY=ON` échouent faute des exécutables correspondants ; P1.A reste ouverte, aucune vérification n'est contournée.

- [ ] P1.B — Plateau plat borné avec caméra existante ; garder le diorama en démonstration distincte. Recette : pan, zoom, orbite, picking du sol et capture du menu.

### Phase 2 — Construire un circuit

- [ ] P2.A — Liste simple des rails posés (ajout, retrait, recherche, limites), pose unique et identifiant stable. Recette sans GPU : doublons, limites, positions obliques et retrait.
- [ ] P2.B — Intégrer le petit catalogue GLB existant au build et au renderer ; commencer avec droit, courbe et aiguillage V4. Recette : vrais modèles affichés dans le jeu, angles et raccords visibles.
- [ ] P2.C — Palette FR/EN, aperçu, rotation, clic pour poser, sélectionner et supprimer ; aimantation sur port libre et refus des poses incompatibles ou manifestement superposées. Pas de transaction générique.
- [ ] P2.D — Connexions simples entre ports et routes internes. Recette : construire à la souris un ovale et une dérivation, sans rail manquant ni chevauchement manifeste.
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

La validation intégrale du HEAD GitHub, le contrôle documentaire et les outils manquants demeurent des blocages de recette à résoudre. Priorité à la liste plate et à l'affichage du premier circuit ; aucune nouvelle fonctionnalité n'est déclarée validée par ce recadrage.
