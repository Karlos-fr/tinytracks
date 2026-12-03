# Plan de nuit — TinyTracks

Travaux à mener en autonomie, sujet par sujet. Les règles d'AGENTS.md et le suivi de PLAN_DE_REALISATION.md restent applicables : une tâche à la fois, contrôle documentaire, tests, build et recette consignée avant chaque commit. Ce qui n'a pas pu être mesuré ou vérifié est signalé, jamais supposé.

**Ordre d'exécution** (choix du propriétaire) : N1, N2, N3, N4, N5, N6, puis N7.

**Règles de la nuit** : un commit par tâche, au format du dépôt, sur main ; la recette de chaque tâche est rédigée « à valider par le propriétaire » et sa case reste vide jusqu'à sa validation ; aucun push sans son accord ; un blocage long est consigné et la tâche suivante est entreprise.

## N1 — Optimisation graphique à rendu identique

**Objectif** : réduire le coût de chaque image (processeur et carte graphique) et le temps de démarrage, sans aucun changement visible.

**Règle absolue** : l'image produite reste identique. Chaque tâche est vérifiée par des captures en jeu de la petite ville (jour, nuit, pluie) comparées à celles d'avant la tâche. Les pistes qui changeraient le rendu (flou en demi-résolution, anticrénelage allégé) sont exclues.

**Méthode** : une tâche par commit ; aucune mesure chiffrée n'est exigée (décision du propriétaire du 4 décembre 2026) ; les tests, le contrôle documentaire et les captures suffisent.

- N1.0 — Banc de mesure et de comparaison : **abandonné** sur décision du propriétaire du 4 décembre 2026 (« annule les mesures, on s'en fiche ») ; le travail entamé a été retiré sans commit.
- [ ] N1.1 — Ne pas recalculer ce qui ne change pas.
  - Emplacements des paramètres du shader cherchés une seule fois au chargement (21 recherches par nom à chaque image aujourd'hui).
  - Listes construites à chaque image (lumières, particules, vues des voitures, ampoules, supports) réutilisées au lieu d'être réallouées.
  - Critère : images identiques, moins d'allocations et de temps processeur par image.
  **Recette Windows du 4 décembre 2026 (à valider par le propriétaire)** — Les 58 emplacements d'uniformes de toy.fs, tiltshift.fs et grade.fs sont lus une seule fois au chargement (`ToyPipeline::cacheLocations`, structures `ToyLocations`, `TiltLocations`, `GradeLocations`) : plus aucun `GetShaderLocation` à l'image. Les listes de l'image vivent dans `drawing::FrameScratch` (nouveau `src/rendering/frame_scratch.hpp`), possédé par le renderer et vidé sans perdre sa capacité : feux du train et des voitures (`appendTrainLights`, `appendCarLights`), lumières locales (`localLightsInto`), ombres de contact, gouttes, clapotis et flocons (`rainDropsInto`, `rainSplashesInto`, `snowFlakesInto`), travées des rails ; `drawNightLights` ne bâtit plus de liste intermédiaire ; les modèles des supports et du pont de chaque style sont résolus une fois après le chargement (`cacheStructureModels`) au lieu d'assembler des noms et de chercher dans le cache à chaque image ; côté session, les positions du train de `WorldLife` sont réutilisées (les vues des voitures, ampoules et lanternes l'étaient déjà par `clear()`). Les fonctions qui renvoient une liste restent, appuyées sur les nouvelles. Tests ajoutés : équivalence exacte des variantes réutilisées (`weather_test`, `toy_render_logic_test`). Commandes : build `p3c-windows-debug` (0 erreur, seuls les deux avertissements C4996 préexistants d'application.cpp), `ctest` 39/39, `check_coding_rules.py` 0 violation, `test_coding_rules.py` et `make_es_shaders.py --check` verts. Captures avant/après (vue d'ensemble de jour et de nuit, pluie de nuit de près) comparées à l'œil et par différence : aucune différence hors des voitures et du train qui ont bougé (jour : 0,16 % de pixels différents, contre 3,9 % entre deux instants d'une même session). Limites : gain non chiffré (pas de mesure, décision du propriétaire) ; les fonctions du domaine qui renvoient des positions par pièce (`decorBulbPositions`, `roadLamps`…) allouent encore à chaque image ; Linux, Web et Android à vérifier.
- [ ] N1.2 — Palette de couleurs partagée.
  - Couleurs des matériaux portées par les sommets ou par une petite texture palette, pour qu'un modèle multicolore (rond-point : 10 primitives, locomotive : 10) se dessine en un seul envoi.
  - Les générateurs de art/ et les exports GLB restent la source de vérité ; la conversion se fait au chargement ou à l'export, reproductible.
  - Critère : images identiques, envois de dessin divisés d'autant.
  **Recette Windows du 4 décembre 2026 (à valider par le propriétaire)** — Au chargement, chaque modèle du cache est converti par `ToyPipeline::preparePalette` en maillages « palette » (nouveau `src/rendering/palette_mesh.hpp/.cpp`, logique pure `buildPaletteChunks`) : primitives concaténées dans leur ordre, couleur de base 8 bits portée par l'attribut couleur, métal et rugosité par le second jeu de coordonnées, émissif par l'attribut tangente, découpage par tranches de 65 535 sommets (indices 16 bits). Les GLB et les générateurs de art/ restent la source ; rien n'est écrit sur disque. `drawModel` dessine un modèle préparé en un envoi par tranche dans la passe d'ombre et la passe de scène (100 modèles sur 100 préparés au lancement, journal « 100 modeles en palette sur 100 ») ; le rond-point (10 primitives) ou la locomotive (10) passent de 10 envois à 1 par passe. Les passes plates (halos additifs, ombre du groupe soulevé) et les copies animées des aiguillages gardent le dessin par primitive. toy.vs/toy.fs reçoivent la matière en attributs `flat` (non interpolés, donc exacts) et un uniforme `uPaletteOn` ; la teinte est appliquée dans le shader par `paletteTint`, qui reproduit le produit entier tronqué de `DrawModelEx`. Raylib recopiant les sommets des GLB dans `animVertices`, la conversion vérifie que ces copies sont identiques avant de fusionner. Tests ajoutés : `checkPalette` (ordre, matière par sommet, découpage, refus, et égalité de la teinte du shader avec le produit 8 bits sur les 65 536 paires) ; dans `tinytracks_toy_render_test` (GPU réel), la même scène rendue primitive par primitive puis en palette donne une image au hachage identique, pixel pour pixel, aperçu translucide teinté compris. Commandes : build 0 erreur (avertissements C4996 préexistants), `ctest` 39/39, contrôle documentaire 0 violation, auto-tests et `make_es_shaders.py --check` verts (variantes ES régénérées). Captures avant/après (jour, nuit, pluie de nuit) : différences limitées aux voitures et au train qui ont bougé, décor fixe identique. Limites : l'aperçu de pose, la sélection et le groupe soulevé ne figurent pas dans les captures automatiques (couverts par l'aperçu translucide de la recette GPU) ; mémoire GPU des modèles doublée (copie palette en plus des primitives d'origine, gardées pour les passes plates et les vignettes) ; Linux, Web et Android à vérifier (qualificatif `flat` valide en GLSL ES 3.00, non exécuté).
- [ ] N1.3 — Instanciation des pièces répétées.
  - Les pièces identiques (droits, rampes, courbes, routes, lampadaires, supports) dessinées en un envoi par modèle avec un tableau de positions, dans la passe d'ombre comme dans la scène.
  - Les cas particuliers restent dessinés à part : pièce soulevée, aperçu, sélection, secousses, rebonds de pose, aiguillages animés.
  - Critère : images identiques, envois de dessin fortement réduits sur la petite ville.
  **Recette Windows du 4 décembre 2026 (à valider par le propriétaire)** — `ToyPipeline::drawModel` met en attente les modèles palette opaques (styles GroundLit et VehicleLit : voie, routes, décor, supports, piles et travées de pont, matériel roulant, voitures) et `flush()` les dessine par lots, un `glDrawElementsInstanced` par modèle, par style et par tranche palette, dans la passe d'ombre comme dans la scène ; les données des instances (dix vec4, nouveau `src/rendering/instance_data.hpp/.cpp`, logique pure `packInstance`) sont envoyées en un seul tampon par vidage. Chaque instance porte les matrices MVP, modèle et normales exactement telles que `DrawMesh` les calculerait (mêmes fonctions raymath, même ordre), la quatrième ligne (0, 0, 0, 1) de la MVP orthographique et du modèle affine laissant la place à la teinte (sélection miel, couleur des voitures) et à la matrice des normales ; une matrice non affine retombe sur le dessin isolé. toy.vs et depth.vs lisent ces attributs (locations 6 à 15) quand `uInstanced` vaut 1. Restent dessinés seuls, dans l'ordre d'appel : aperçu et groupe soulevé (translucides, sans ombre), passes additives (halos, clins d'œil, refus), ombre aplatie du groupe soulevé, aiguillages en mouvement (copie de travail non palette) ; la file est vidée avant chacun d'eux, avant tout mélange additif (`draw_world.cpp`) et à la fin de chaque passe. Secousses et rebonds de pose, qui ne changent que la transformation, sont instanciés. Instanciation coupée hors OpenGL 3.3/ES 3.0. Tests ajoutés : `checkInstancePacking` (reconstruction exacte des matrices et de la teinte telle que dans toy.vs, refus des matrices non affines) ; recette GPU `tinytracks_toy_render_test` : la scène dessinée par lots instanciés, puis un par un, puis primitive par primitive donne trois images au hachage identique, et le compteur `instancesDrawn()` prouve que les lots ont servi. En jeu, le journal `TINYTRACKS_FRAME_STATS=1` compte environ 790 instances par image (deux passes) sur la petite ville. Commandes : build 0 erreur (C4996 préexistants), `ctest` 39/39, contrôle documentaire 0 violation, auto-tests et `make_es_shaders.py --check` verts. Captures avant/après (jour, nuit, pluie de nuit) : seules les voitures, le train et quelques feux clignotants diffèrent (déplacés entre les deux prises), décor fixe identique. Limites : l'ordre de dessin entre modèles différents change dans la scène (sans effet visible : test de profondeur, aucune surface coplanaire en conflit constatée sur la petite ville) ; aperçu, sélection et groupe soulevé non couverts par les captures automatiques ; Linux, Web et Android à vérifier (`layout(location)` en GLSL ES 3.00 non exécuté).
- [ ] N1.4 — Assemblage statique du circuit.
  - Voie, routes, ponts, supports et décor fusionnés en quelques gros maillages regroupés par matériau, reconstruits seulement quand le circuit change (pose, suppression, pont, chargement).
  - Combiné avec N1.3 : instanciation pour ce qui bouge ou se répète, assemblage pour le décor fixe.
  - Critère : images identiques, reconstruction assez rapide pour ne pas créer d'à-coup à la pose d'une pièce.
  **Recette Windows du 4 décembre 2026 (à valider par le propriétaire)** — Tâche **écartée**, sans code, au profit de N1.3 (consigne : garder la plus simple quand les deux se recouvrent). Constat : depuis N1.2 et N1.3, tout le circuit fixe (voie, routes, ponts, supports, décor) est déjà dessiné en un envoi par type de pièce et par passe, sans découpage par matériau (la palette porte les matières) ; un assemblage statique ne gagnerait plus que le passage d'une vingtaine d'envois à un ou deux. En contrepartie il faudrait : reconstruire les gros maillages à chaque pose, suppression, pont ou chargement, et aussi à chaque sélection, secousse ou rebond (ces pièces quittent l'assemblage le temps de l'effet), avec un risque d'à-coup ; dupliquer en mémoire la géométrie de tout le circuit ; perdre la teinte par pièce (sélection) et l'élimination par pièce prévue en N1.5 ; surtout, cuire les sommets dans le repère du monde sur le processeur change l'arrondi des positions (modèle × sommet calculé à part au lieu de la MVP complète du GPU), donc l'image ne serait plus identique au pixel près, alors que N1.2 et N1.3 le sont (hachages égaux dans `tinytracks_toy_render_test`). Aucune commande de build n'est concernée (tâche documentaire) ; à reconsidérer seulement si une mesure montrait le coût des envois instanciés encore significatif.
- [ ] N1.5 — Ne pas dessiner l'invisible.
  - Pièces hors du cadre de la caméra ignorées dans la passe de scène ; pièces hors de la zone d'ombre ignorées dans la passe d'ombre.
  - Voitures, ampoules et particules calculées seulement près du regard.
  - Critère : images identiques.
  **Recette Windows du 4 décembre 2026 (à valider par le propriétaire)** — Nouveau `src/rendering/view_volume.hpp/.cpp` (logique pure) : `ViewVolume` tire les six plans de découpage d'OpenGL d'une matrice vue × projection et `mayContain` écarte une sphère entièrement hors d'un plan, avec une marge prudente ; `sphereAroundBox` et `transformSphere` (allongement majoré, même pour une matrice cisaillée). La chaîne capture le volume de chaque passe à son ouverture (caméra pour la scène, soleil pour la carte d'ombre, mêmes matrices que `DrawMesh`) et `drawModel` n'envoie pas un modèle palette dont la sphère, calculée au chargement et placée par sa transformation, sort du volume : pièces, supports, ponts, train et voitures, dans les deux passes. Les ampoules (`drawBulbs`, `drawNightLights`), les halos (`drawGlows`), les gouttes, clapotis et flocons (`drawWeather`) hors du cadre ne sont plus envoyés. Comme le GPU n'aurait produit aucun fragment pour eux, l'image et la carte d'ombre sont inchangées. Non fait, car cela changerait l'image : les feux des voitures et du train hors du cadre restent calculés, puisqu'ils éclairent parfois le bord visible et que le choix des 32 lumières les plus proches du regard en dépend. Tests ajoutés : `checkViewVolume` (sphères dedans, dehors, à cheval, volume illimité, valeurs non finies, sphère tournée, mise à l'échelle et cisaillée) ; recette GPU : une locomotive placée loin hors de l'image est écartée dans les deux passes (compteur `modelsCulled()` + 2) et l'image garde exactement le même hachage. Commandes : build 0 erreur (C4996 préexistants), `ctest` 39/39, contrôle documentaire 0 violation, auto-tests et `make_es_shaders.py --check` verts. Captures avant/après (jour, nuit, pluie de nuit, neige en suivi du train) : seuls diffèrent les véhicules déplacés et la neige qui tombe ; décor fixe identique, flocons et gouttes présents jusqu'aux bords. Limites : gain non chiffré ; sur la vue d'ensemble de la petite ville presque tout est visible, le gain vaut surtout pour les vues rapprochées et la passe d'ombre ; Linux, Web et Android à vérifier.
- [ ] N1.6 — Carte d'ombre recalculée seulement si nécessaire.
  - Ombre recalculée quand la direction du soleil ou un objet change ; sinon, carte de l'image précédente réutilisée. Variante : ombre statique en cache et ombres des objets mobiles (train, voitures, barrières) ajoutées.
  - Critère : images identiques à chaque instant, y compris pendant le cycle jour/nuit et quand le train roule.
  **Recette Windows du 4 décembre 2026 (à valider par le propriétaire)** — La passe d'ombre est désormais enregistrée : `beginShadowPass` n'efface plus la carte, les instances (N1.3) s'accumulent, et `endShadowPass` compare leur signature exacte (modèle, style, nombre et données de chaque instance, dont les matrices MVP qui portent la direction du soleil et le cadrage) à celle de la carte en place ; identique, la carte de l'image précédente est gardée sans aucun dessin, sinon elle est effacée et entièrement redessinée. Un dessin isolé pendant la passe (aiguillage en mouvement) abandonne l'enregistrement : la carte est alors dessinée au fil des appels comme avant, et le cache invalidé. Changement de qualité, rechargement ou bascule de l'instanciation invalident aussi le cache. La variante « décor fixe en cache, véhicules ajoutés » a été écrite puis retirée : la recopie de la profondeur 2048² (`glBlitFramebuffer`) à chaque image coûtait davantage que le dessin instancié du décor (mesure locale en Release, petite ville : 11,1 ms par image contre 9,0 ms sans cache), alors que la reprise simple est neutre ou légèrement favorable (8,7 ms contre 9,0 ms) et sert à chaque image où la simulation n'a pas avancé (environ 30 % des images non bridées). Ajouts : `ToyPipeline::setShadowCaching`, compteur `shadowReuses()`, variable de développement `TINYTRACKS_SHADOW_CACHE=0` et compteurs dans le journal `TINYTRACKS_FRAME_STATS=1`. Recette GPU `tinytracks_toy_render_test` : même scène deux fois, carte reprise (compteur + 1) et image au même hachage ; locomotive ajoutée, carte redessinée et image identique à celle d'une carte dessinée sans cache. Commandes : build Debug et Release 0 erreur (C4996 préexistants), `ctest` 39/39, contrôle documentaire 0 violation, auto-tests et `make_es_shaders.py --check` verts. Captures avant/après (jour, nuit, pluie de nuit) : seules les voitures et le train déplacés, avec leurs ombres, diffèrent. Limites : les mesures sont indicatives (une machine, une prise par réglage) ; dans une ville où les voitures roulent, la carte est redessinée presque à chaque pas de simulation, le gain réel est donc modeste ; Linux, Web et Android à vérifier.
- [ ] N1.7 — Lumières de nuit triées par zone.
  - Le shader n'évalue pour chaque pixel que les lumières dont la portée l'atteint, au lieu de parcourir les 32 lumières (la contribution d'une lumière hors de portée est déjà nulle).
  - Critère : images identiques de nuit, temps de la passe de scène réduit.
  **Recette Windows du 4 décembre 2026 (à valider par le propriétaire)** — Deux écarts sans effet sur l'image. Côté processeur, `uploadSceneUniforms` n'envoie plus que les lumières retenues (au plus 32, les plus proches du regard, choix inchangé) dont la sphère de portée atteint le volume de la caméra (`keepLightsInView`, dans `view_volume.hpp/.cpp`) : une telle lumière n'éclaire aucun fragment dessiné, et les autres gardent leur ordre, donc la même somme dans le shader ; le volume de la passe est désormais capturé avant l'envoi des uniformes. Côté GPU, `localLights()` de toy.fs écarte une lumière hors de portée par la distance au carré, avant la racine carrée, puis garde le test d'origine sur la distance : le calcul des lumières atteintes est inchangé, seule une contribution déjà nulle (à 10⁻¹⁴ près à la limite exacte de la portée) peut être sautée. Le sous-ensemble de lumières par dessin a été écarté : avec l'instanciation (N1.3), un envoi couvre des pièces de tout le plateau. Tests ajoutés : `keepLightsInView` dans `checkViewVolume` (lumières dans le cadre gardées dans l'ordre, les autres écartées, volume illimité) ; recette GPU : une lampe hors du cadre ajoutée devant une lampe visible n'est pas envoyée (compteur `lightsSkipped()` + 1) et l'image garde le hachage de la lampe visible seule. Journal `TINYTRACKS_FRAME_STATS=1` : compteur « lumieres ecartees ». Commandes : build 0 erreur (C4996 préexistants), `ctest` 39/39, contrôle documentaire 0 violation, auto-tests et `make_es_shaders.py --check` verts (variantes ES régénérées). Captures avant/après (nuit d'ensemble, pluie de nuit de près sous un lampadaire, jour) : flaques de lumière des lampadaires identiques, seules les lumières des véhicules déplacés diffèrent. Limites : gain non chiffré, surtout sensible en vue rapprochée la nuit ; Linux, Web et Android à vérifier.
- [ ] N1.8 — Pluie et neige envoyées d'un bloc.
  - Les 1 300 gouttes, les clapotis et les flocons regroupés en un seul envoi par type au lieu d'un tracé par particule.
  - Critère : images identiques sous la pluie et sous la neige.
  **Recette Windows du 4 décembre 2026 (à valider par le propriétaire)** — Constat de départ : gouttes, clapotis et flocons passaient déjà par le lot unique de rlgl (un envoi au GPU par vidage), mais chaque particule coûtait au processeur un appel de dessin complet, `MatrixLookAt` compris pour chaque panneau, et 72 sinus ou cosinus pour chaque anneau. Désormais `drawWeather` envoie les 1 300 traînées de pluie dans un seul bloc `rlBegin(RL_LINES)`, les flocons, gouttelettes et halos (`drawGlows`) par le nouveau `drawing::BillboardBrush` (`draw_effects.hpp`) dont le repère de caméra est calculé une fois par image, et les anneaux des clapotis avec un cercle unité calculé une fois par image. Les sommets, coordonnées de texture et couleurs sont ceux de `DrawLine3D`, `DrawBillboard` et `DrawCircle3D` de Raylib 6.0, même suite d'opérations flottantes, dans le même ordre. Non fait, car l'image changerait : les anneaux et les gouttelettes des clapotis restent alternés (un regroupement par type inverserait l'ordre du mélange alpha là où ils se chevauchent) ; le GPU reçoit donc toujours deux envois par clapotis au sein du lot de rlgl. Test ajouté dans `tinytracks_toy_render_test` (GPU réel) : 300 panneaux translucides qui se chevauchent, dessinés par `DrawBillboard` puis par le pinceau, donnent deux images au hachage identique. Commandes : build 0 erreur, `ctest` 39/39, contrôle documentaire 0 violation, auto-tests et `make_es_shaders.py --check` verts. Captures avant/après (pluie de nuit de près, deux instants ; neige en suivi du train ; jour) : traînées, anneaux, gouttelettes et flocons de même aspect, différences limitées au tirage animé des particules et aux véhicules. Limites : gain processeur non chiffré ; Linux, Web et Android à vérifier.
- [ ] N1.9 — Démarrage plus rapide.
  - Vignettes des pièces gardées sur disque (invalidées si le catalogue ou les modèles changent) ou rendues pendant l'écran de chargement.
  - Critère : vignettes identiques, démarrage plus court.
  **Recette Windows du 4 décembre 2026 (à valider par le propriétaire)** — Tâche **écartée** après mesure, sans code conservé. Une instrumentation temporaire (journal horodaté par `GetTime()` entre les étapes de `RaylibRenderer::open`, build Release, deux lancements, retirée ensuite) donne : fenêtre et police 0,48 à 0,50 s ; modèles du catalogue et du matériel roulant 0,22 à 0,54 s ; supports et ponts 0,15 à 0,50 s ; **vignettes des 27 pièces du catalogue 0,04 s** ; compilation des shaders et cibles 0,34 à 0,64 s ; préparation des palettes (N1.2) 0,09 s ; total 1,4 à 2,4 s (le second lancement profite des caches du système et du pilote). Les vignettes pèsent donc environ 2 à 3 % du démarrage : un cache sur disque (lecture et décodage de 27 PNG, clé de hachage du catalogue et des GLB, emplacement de stockage propre à chaque plateforme, invalidation) coûterait presque autant qu'il économise, et elles sont déjà rendues pendant l'écran de chargement. Le risque (vignettes périmées, écritures dans le dossier du joueur, différences Web et Android) l'emporte sur un gain de quelques centièmes de seconde. Pistes plus utiles, hors de cette tâche : chargement des GLB en parallèle de la compilation des shaders, ou cache des programmes compilés (`glGetProgramBinary`, à vérifier sur chaque plateforme). Aucune commande de build n'est concernée par ce constat ; la mesure n'a été faite que sous Windows, sur une seule machine.

**Recette du sujet** : captures avant/après identiques, 39 tests CTest et contrôle documentaire verts, plateformes testées consignées (Windows ; Linux, Web et Android à vérifier plus tard).

## N2 — Locomotive à vapeur

**Objectif** : une seconde locomotive, à vapeur, originale et jouet, avec bielles animées et fumée vivante, choisie par le joueur à côté de la diesel actuelle (préparation de P8.D, variantes de matériel roulant).

**Choix du propriétaire** : la vapeur s'ajoute à la diesel, au choix du joueur ; silhouette classique avec tender ; vert sapin et laiton. Modèle original produit par les générateurs de art/, sans reprendre de locomotive existante identifiable (AGENTS.md, section 8).

- [ ] N2.1 — Modèles de la locomotive et du tender (art/prototypes/rolling_stock).
  - Locomotive : châssis rigide à trois grandes roues motrices couplées et un petit essieu porteur avant ; chaudière ronde vert sapin, cerclages, dôme et cheminée évasée en laiton, cabine crème, chasse-pierres, phare, roues rouges à rayons et manetons visibles, cylindres de chaque côté.
  - Pièces mobiles exportées à part pour être animées : bielle d'accouplement, bielle motrice, tige de piston et crosse, barres de distribution simplifiées.
  - Tender à deux essieux, soute à charbon et caisse à eau, mêmes couleurs.
  - Générateur paramétré et reproductible, budgets de polygones, pivots et dimensions documentés, ressources ajoutées à leur registre avec licence et origine.
  **Recette Windows du 4 décembre 2026 (à valider par le propriétaire)** — `art/prototypes/rolling_stock/generate.py` produit onze nouveaux GLB dans `assets/models/` : `loco_steam` (caisse de 24 studs sans roues ni bielles : longerons, tablier vert foncé bordé de laiton, boîte à fumée graphite et phare émissif, chaudière vert sapin à quatre cerclages laiton, dôme, soupape et cheminée évasée en laiton, cylindres et boîtes à tiroir, glissières, chasse-pierres rouge à barreaux, cabine crème ouverte à l'arrière avec façade de foyer et porte orangée, toit vert), `steam_tender` (16 studs, longerons extérieurs, caisse à eau, soute à charbon en blocs fixes), trois essieux à roues rouges à rayons (`steam_driver_wheelset` rayon 0,16 avec contrepoids et manetons calés à 0° et 90°, `steam_pony_wheelset` 0,09, `steam_tender_wheelset` 0,11) et six pièces mobiles centrées sur leur articulation (`steam_coupling_rod`, `steam_connecting_rod`, `steam_crosshead` avec la tige de piston, `steam_return_crank`, `steam_eccentric_rod`, `steam_valve_rod`). Repère, écartement, largeur de caisse et dessus du rail identiques à la diesel ; cotes, pivots, plans des bielles, couleurs et budgets (6 300 triangles pour la caisse, 3 312 par essieu moteur, 92 à 180 par bielle) consignés dans `art/prototypes/rolling_stock/README.md`, registre des ressources du matériel roulant, avec origine (création originale générée, aucune machine identifiable reprise) et licence. Le générateur vérifie étanchéité, budgets, largeur (0,922), hauteur (1,132, sous les 1,178 de la diesel qui fixent le gabarit des ponts), longueur, roues sur le rail et gabarit balayé en courbe R40 (0,574 pour la locomotive, 0,441 pour le tender, limite 0,613 sous les poutres du pont à treillis). Reproductibilité : régénération avec les versions épinglées (numpy 2.3.5, trimesh 4.11.1) sous Windows, les cinq GLB existants sont identiques octet pour octet. Test ajouté dans `tinytracks_toy_render_logic_test` : normales et arêtes vives des onze GLB, phare émissif et laiton métallique de `loco_steam`. Commandes : build `p3c-windows-debug` 0 erreur, `ctest` 39/39, contrôle documentaire 0 violation, auto-tests, `make_es_shaders.py --check` et `validate_rail_catalog.py` verts. Aperçu logiciel de l'assemblage (caisse, roues et bielles posées par la cinématique prévue pour N2.3) : `build/n2/n2_1_apercu_modeles.png`. Limites : modèles pas encore visibles en jeu (N2.2) ; distribution simplifiée sans coulisse ; Linux, Web et Android à vérifier.
- [ ] N2.2 — Composition et circulation.
  - Le train à vapeur se compose de la locomotive, du tender puis des wagons ; la locomotive roule sur son châssis rigide (pas de bogie), le tender sur ses deux essieux.
  - Attelage, inscription en courbe, rampes, ponts, passages à niveau et feux de la locomotive (phare, feux arrière) comme pour la diesel ; ombre de contact et lumière de nuit adaptées.
  - Critère : tours complets sans arrêt ni décrochage sur la petite ville et les circuits de recette (rampes, ponts, courbes R32 à R120), testés sans GPU.
- [ ] N2.3 — Bielles et mécanisme animés.
  - Positions calculées à partir de la rotation des roues déjà connue du train : bielle d'accouplement qui décrit un cercle en restant horizontale, bielle motrice qui relie la crosse au maneton de la roue du milieu, tige de piston qui coulisse dans le cylindre, barres de distribution qui suivent ; marche arrière comprise.
  - Logique pure testable (positions des manetons et des bielles selon l'angle des roues), dessin dans le renderer.
  - Critère : aucune bielle ne se sépare de son maneton, à toute vitesse et en marche arrière.
- [ ] N2.4 — Fumée et vapeur.
  - Bouffées de fumée à la cheminée au rythme des roues (quatre par tour), plus serrées avec la vitesse, plus épaisses à l'accélération, mince filet à l'arrêt ; elles montent, gonflent, s'estompent et sont poussées par le vent de la météo.
  - Jet de vapeur blanc des purgeurs au démarrage, au ras des rails.
  - De nuit : fumée plus sombre, lueur douce du foyer dans la cabine.
  - Logique pure testable (rythme, nombre et âge des bouffées), dessin doux dans le style des flocons et de la vapeur de l'écran de chargement.
  - Critère : rythme fidèle aux tours de roue, aucune bouffée à l'arrêt complet hormis le filet.
- [ ] N2.5 — Choix de la locomotive.
  - Le joueur choisit sa locomotive en la posant depuis le groupe « Matériel roulant » de la barre d'outils (voir N3) ; le tender est posé et attelé automatiquement derrière la vapeur.
  - Le circuit enregistré mémorise le type de chaque locomotive.
  - Critère : tests de la pose, de la session et du fichier de circuit (écriture, relecture, valeur absente ou inconnue refusée).

**Recette du sujet** : captures en jeu de jour et de nuit (bielles en mouvement, fumée, vapeur au démarrage, marche arrière), courte vidéo de la vapeur sur la petite ville, tests verts, plateformes testées consignées.

## N3 — Poser les trains et les wagons

**Objectif** : le joueur pose lui-même locomotives et wagons, compose ses trains, en fait rouler autant qu'il veut, et les voit dérailler de façon spectaculaire s'ils se percutent.

**Choix du propriétaire** : aucune limite de nombre de trains en jeu ; collisions = beau déraillement « juicy » ; trois nouveaux wagons ; pilotage du train actif sélectionné.

- [ ] N3.1 — Groupe « Matériel roulant » dans la barre d'outils.
  - Tuiles : locomotive diesel, locomotive à vapeur (tender attelé automatiquement), wagon porte-conteneurs et les trois nouveaux wagons (N3.2) ; vignettes rendues comme celles des pièces, info-bulles traduites.
  - Pose sur un rail : le véhicule s'aimante dans l'axe de la voie, aperçu fantôme vert ou rose comme les pièces ; sens de marche choisi par l'outil Tourner ou en glissant dans le sens voulu ; pose refusée hors voie, sur un véhicule ou à cheval sur une extrémité libre.
  - Annuler et rétablir couvrent toutes les poses, suppressions et déplacements de véhicules.
- [ ] N3.2 — Trois nouveaux wagons.
  - Wagon-citerne, tombereau chargé (bois ou charbon) et voiture de voyageurs, originaux, couleurs jouet, produits par les générateurs de art/ avec les mêmes bogies et essieux, ressources documentées.
- [ ] N3.3 — Attelage, dételage et manœuvres.
  - Un wagon posé contre l'extrémité d'un train s'y attelle avec un petit rebond ; posé seul, il reste garé sur la voie.
  - Un clic entre deux véhicules les dételle ; un train qui pousse lentement des véhicules garés s'y attelle (au-delà d'une vitesse d'accostage, c'est une collision : N3.6).
  - Supprimer un véhicule avec l'outil Supprimer ; soulever un train ou un groupe de wagons et le reposer ailleurs.
- [ ] N3.4 — Plusieurs trains et train actif.
  - Autant de trains et de wagons garés que le joueur en pose ; seule une borne technique haute protège les fichiers et la mémoire (AGENTS.md, section 7 : tailles excessives refusées au chargement), documentée et testée.
  - Un clic sur un train le rend actif : les touches et le compteur de vitesse le pilotent, un léger halo le désigne ; les autres trains gardent leur vitesse.
  - Le premier lancement et la démonstration posent un train comme aujourd'hui ; un train n'est plus reposé automatiquement ailleurs quand son rail disparaît (il déraille, N3.6).
- [ ] N3.5 — Le monde partagé entre tous les trains.
  - Passages à niveau, aiguillages occupés (bascule interdite sous un train), feux des trains de nuit, ombres de contact et mode contemplation (qui suit les trains à tour de rôle) tiennent compte de tous les trains et wagons.
  - Simulation à pas fixe et ordre de traitement explicite pour rester déterministe (AGENTS.md, section 7).
- [ ] N3.6 — Collisions et déraillement « juicy ».
  - Détection : deux véhicules qui se touchent (rattrapage, face-à-face, croisement, aiguillage pris en écharpe) ou un train qui arrive sur un rail supprimé ou au bout d'une voie à vitesse élevée.
  - Déraillement : les véhicules quittent la voie et partent selon leur vitesse et l'angle du choc ; ils sautent, pivotent, rebondissent et glissent, se couchent sur le flanc, se décrochent les uns des autres ; violence proportionnelle à la vitesse. Mouvement physique simplifié, déterministe, calculé dans une logique pure testable.
  - Effets : petite secousse de la caméra, nuage de poussière, étincelles aux points de choc, bouffées de vapeur pour la vapeur, éclats légers ; la locomotive renversée garde ses feux.
  - Réparation : un clic sur un véhicule déraillé le remet sur la voie la plus proche (ou l'outil Supprimer le retire) ; annuler revient avant le choc.
  - Critère : tests sans GPU (détection, trajectoires bornées et déterministes, aucun véhicule sous le sol ni hors du plateau, réparation), captures et courte vidéo d'un déraillement.
- [ ] N3.7 — Sauvegarde.
  - Le fichier de circuit garde tous les trains (type de locomotive, ordre et type des véhicules, sens, position, vitesse nulle), les wagons garés et les véhicules déraillés ; les fichiers actuels à un seul train restent lus (champ facultatif, format 1 inchangé si compatible, sinon migration documentée et testée).
  - Critère : écriture, relecture, fichiers anciens, valeurs absentes, inconnues ou excessives refusées sans toucher à la partie.

**Recette du sujet** : captures et courte vidéo (pose, attelage, deux trains qui se croisent, déraillement), tests verts, plateformes testées consignées.

## N4 — Arbres variés et saisons

**Objectif** : des arbres de plusieurs essences, tous différents grâce à une graine, qui changent d'aspect au fil des saisons du jeu.

**Choix du propriétaire** : saisons qui défilent avec les journées du jeu (réglage Automatique ou saison figée) ; pose arbre par arbre et pinceau à forêt ; six essences et un buisson.

- [ ] N4.1 — Modèles des essences (art/prototypes/decor).
  - Chêne rond, bouleau élancé au tronc blanc, peuplier en fuseau, arbre fruitier, sapin, pin parasol et buisson, originaux, style jouet.
  - Chaque essence exporte quelques variantes de forme (houppiers en boules ou en cônes, nombre de branches) et des parties séparées : tronc et branches, feuillage, fleurs, fruits, neige posée, pour que la saison change l'aspect sans nouveau modèle.
  - Générateur paramétré et reproductible, budgets de polygones adaptés à des centaines d'arbres, ressources documentées.
- [ ] N4.2 — Graine et variété.
  - Chaque arbre posé reçoit une graine, sauvegardée avec le circuit ; elle choisit la variante et fait varier la hauteur, l'ampleur, l'inclinaison, la rotation et la nuance de vert, de façon déterministe.
  - Logique pure testable : même graine, même arbre ; graines différentes, arbres visiblement différents dans des bornes fixées.
  - Dessin compatible avec l'instanciation de N1.3 (une variante = un modèle partagé, le reste en paramètres par instance).
- [ ] N4.3 — Cycle des saisons.
  - Les saisons défilent avec les journées du jeu (durée d'une saison en journées à fixer et documenter) ; réglage « Saison » dans Options > Graphismes : Automatique, Printemps, Été, Automne, Hiver ; propriété facultative de settings.json (format 1 inchangé).
  - Saison affichée discrètement près de l'heure du monde.
  - Lien avec la météo : épisodes de neige plus fréquents en hiver, absents en été.
- [ ] N4.4 — Aspect selon la saison.
  - Printemps : vert tendre, fleurs blanches ou roses sur les fruitiers, quelques pétales qui volent.
  - Été : feuillage dense vert profond, fruits rouges.
  - Automne : orangé, roux et jaune, nuance propre à chaque arbre, feuilles qui tombent et tapis de feuilles au pied.
  - Hiver : feuillus nus, persistants poudrés de neige, la neige de la météo s'y ajoute.
  - Passage d'une saison à l'autre en fondu progressif, arbre par arbre (décalage tiré de la graine) ; houppiers qui se balancent légèrement avec le vent de la météo.
- [ ] N4.5 — Pose des arbres.
  - Tuile « Arbres » dans le groupe décor : essence au choix ou au hasard, aperçu fantôme, rotation, déplacement, suppression, annuler et rétablir comme les autres pièces.
  - Pinceau à forêt : en glissant, des arbres naissent autour du pointeur, espacés naturellement, sans empiéter sur les voies, les routes ni les autres décors ; pinceau gomme pour en retirer ; graines tirées de façon reproductible.
  - Sauvegarde : essence, position, rotation et graine de chaque arbre ; fichiers anciens toujours lus.
- [ ] N4.6 — Arbres dans la démonstration.
  - Bosquets et alignements dans la petite ville (bords de rocade, intérieur de l'ovale, abords du rond-point), sans gêner la circulation ni la vue sur le pont.

**Recette du sujet** : captures des quatre saisons sur la petite ville, courte vidéo d'un passage d'une saison à l'autre et du pinceau à forêt, fluidité vérifiée avec des centaines d'arbres, tests verts, plateformes testées consignées.

## N5 — Aiguillages de tous les rayons et variantes

**Objectif** : une famille complète d'aiguillages alignée sur les courbes (R32 à R120), plus les variantes symétrique, courbe, triple et communication.

**Choix du propriétaire** : tous les rayons R32 à R120 ; toutes les variantes proposées.

- [ ] N5.1 — Aiguillages simples de chaque rayon.
  - Gauche et droit pour R32, R40 (existant, inchangé), R56, R72, R88, R104 et R120.
  - Voie déviée qui tourne du même angle qu'une courbe de son rayon (22,5° pour R32 à R56, 11,25° pour R72 à R120) puis se prolonge droite ; voie directe de longueur entière (multiple de 2 unités) ; la voie déviée se termine sur un raccord valide et se prolonge naturellement par des courbes du même rayon.
  - Géométrie des raccords et modèles produits par le même générateur (art/prototypes/p203), comme l'aiguillage R40 : une seule définition géométrique pour le modèle et les ports (AGENTS.md, section 8).
- [ ] N5.2 — Aiguillage symétrique (Y).
  - Les deux branches s'écartent chacune de la moitié de l'angle, pour les rayons où la demi-déviation tombe sur un cap valide ; levier à deux positions.
- [ ] N5.3 — Aiguillage courbe.
  - Deux voies courbes de rayons voisins à 2 unités d'entraxe (R56 extérieure et R40 intérieure, puis les paires plus grandes), gauche et droit, pour bifurquer en pleine courbe entre ovales concentriques.
- [ ] N5.4 — Aiguillage triple.
  - Gauche, tout droit et droite dans une même pièce ; levier à trois positions (un clic fait le tour gauche → droit → droite) ; aiguilles animées pour les trois routes.
- [ ] N5.5 — Communication.
  - Deux aiguillages assemblés en une pièce qui fait passer d'une voie à la voie parallèle voisine (entraxe 2 unités), dans les deux sens ; un seul levier qui bascule les deux.
- [ ] N5.6 — Intégration commune.
  - Catalogue : ports, routes, emprises et modèles validés par les outils de validation et de mutations ; aiguilles animées, levier cliquable, bascule interdite sous un train, rails et ouvrages en hauteur (supports, ponts si le gabarit le permet), sauvegarde des positions de levier ; trains et trafic de N3 compris.
  - Barre d'outils : groupe « Aiguillages » avec une fenêtre de choix par type, rayon et côté, comme les courbes ; info-bulles traduites ; vignettes.
  - Critère : tests sans GPU de chaque pièce (raccords, routes, prolongement par les courbes du même rayon, tours de train sur chaque branche, bascule et occupation), captures en jeu.

**Recette du sujet** : un circuit de recette avec chaque aiguillage et chaque variante parcouru par un train sur toutes ses branches, captures, tests verts, plateformes testées consignées.

## N6 — Pièces de voie complexes

**Objectif** : les pièces complexes d'un grand catalogue de rails pour briques (relevées dans le catalogue TrixBrix), refaites avec nos propres modèles et la géométrie de notre grille, en plus de N5.

**Choix du propriétaire** : les treize pièces présentées (schémas vus de dessus du 3 décembre 2026). Les modèles sont originaux : on reprend des types de pièces, pas l'apparence d'un produit (AGENTS.md, section 8).

- [ ] N6.1 — Traversées-jonctions double et simple (TJD, TJS) : deux voies qui se croisent en biais, passage de l'une à l'autre dans les deux sens (double) ou un seul (simple) ; leviers et aiguilles animés ; rayons cohérents avec N5.
- [ ] N6.2 — Communications double et géante : deux voies parallèles reliées en X avec croisement central ; version multi-voies (trois ou quatre voies parallèles) ; leviers indépendants par aiguillage.
- [ ] N6.3 — Faisceau de voies : gare de triage à 3 ou 4 voies parallèles, gauche ou droite, prolongeable par un aiguillage perpendiculaire de faisceau.
- [ ] N6.4 — Virage compact : virage à 90° qui contient trois aiguillages et ouvre plusieurs voies courbes parallèles, gauche et droite.
- [ ] N6.5 — Embranchement en T et double Y : voie qui part à gauche et à droite à angle droit (rayons mixtes) ; deux fourches en Y imbriquées sur deux rayons voisins.
- [ ] N6.6 — Croisements en biais et en étoile : 45° gauche et droit, 22,5°, 90° court et long, croisement en étoile (plusieurs voies au même point).
- [ ] N6.7 — Croisements traversants : une courbe qui passe sur une voie droite, et deux arcs qui se coupent, pour les rayons où la géométrie tombe sur la grille.
- [ ] N6.8 — Aiguillages à entraxe personnalisé : voie déviée qui arrive collée ou très proche de la voie directe (entraxe réduit à fixer d'après notre gabarit), en simple, triple et communication, pour serrer les voies en gare.
- [ ] N6.9 — Section de dételage : portion de voie qui détèle les véhicules arrêtés dessus (avec l'attelage de N3), signalée au sol ; aucun effet sur un train qui la franchit sans s'arrêter.
- [ ] N6.10 — Intégration commune, comme N5.6 : définitions du catalogue validées (ports, routes, emprises, collisions entre voies qui se croisent sur une même pièce), modèles par les générateurs de art/ avec une seule définition géométrique, leviers, occupation par les trains, poses en hauteur si le gabarit le permet, sauvegarde, groupe de la barre d'outils et vignettes, tests sans GPU avec un train sur chaque route.

**Recette du sujet** : un circuit de recette par famille (jonctions, communications, faisceau, croisements) parcouru par des trains sur toutes les routes, captures, tests verts, plateformes testées consignées. Les pièces dont la géométrie ne tombe pas sur notre grille sont signalées et adaptées, jamais forcées.

## N7 — Compilation et recette Linux, Web et Android

**Objectif** : remettre les trois autres plateformes au niveau de Windows : elles compilent, leurs tests passent et le jeu tourne avec toutes les fonctions récentes (ville, voitures, météo, jour et nuit, menu, chargement). Point de départ : recette P3.C (Linux et Web affichaient le plateau ; Android se fermait au démarrage faute de lire ses ressources dans l'APK) et tout le code écrit depuis, compilé seulement avec MSVC.

**Choix du propriétaire** : Android testé sur émulateur seulement ; en cas de blocage long (outil manquant, bogue profond), consigner précisément et passer à la plateforme suivante, décision au matin. Toujours en local, sans workflow GitHub Actions (AGENTS.md, section 10).

- [ ] N7.0 — Environnements.
  - Retrouver ou réinstaller : chaîne Linux sous WSL2 (Ubuntu, GCC 14, LLVM 20, Xvfb), emsdk 7.0.0, SDK et NDK Android, émulateur et image système.
  - Script de vérification des outils (`tools/`) qui dit clairement ce qui manque avant toute compilation.
- [ ] N7.1 — Linux.
  - Remettre le build en état (GCC et Clang, plus stricts que MSVC), puis CTest complet, formatage, clang-tidy, ASan et UBSan, identité binaire des GLB générés.
  - Lancement du jeu sous Xvfb : captures de la petite ville, du menu Options, de la pluie et de la nuit.
- [ ] N7.2 — Web.
  - Build WebGL2 avec les variantes GLSL ES des shaders ; vérifier neige, traces dans la neige (texture d'une composante), flou de profondeur, lumières locales, écran de chargement.
  - Chargement découpé sur plusieurs images pour que l'écran de chargement s'anime vraiment (la boucle bloquante actuelle n'affiche rien sous le Web).
  - Stockage réel IndexedDB (réglages, circuit), entrées souris, molette et clavier ; raccourcis réservés par le navigateur (Échap, Ctrl+W qui ferme l'onglet au lieu d'annuler, Ctrl+Tab) détectés et contournés.
  - Taille du téléchargement et temps de démarrage mesurés.
- [ ] N7.3 — Android.
  - Lecture de toutes les ressources depuis l'APK par l'`AAssetManager` (modèles, police, shaders, catalogue, traductions) : le blocage de P3.C.
  - Tactile : pincer pour zoomer, deux doigts pour tourner la caméra, appui long pour soulever une pièce ; barre d'outils et menu à la taille du doigt.
  - Cycle de vie : mise en arrière-plan et retour, rotation de l'écran, perte du contexte graphique avec rechargement des ressources GPU ; bouton Retour équivalent à Échap ; stockage interne des réglages et du circuit.
  - Recette sur émulateur : APK installé et lancé, captures, aucun plantage en 10 minutes de jeu.
- [ ] N7.4 — Recette commune.
  - Même scène de référence sur les quatre plateformes, captures comparées à Windows, écarts consignés (formes, couleurs, performances).
  - `docs/BUILD.md` mis à jour avec les commandes réellement exécutées et les versions des outils ; aucune réussite supposée pour une plateforme non lancée.

**Recette du sujet** : tableau par plateforme (build, tests, lancement, captures, écarts, blocages consignés), mis à jour aussi dans PLAN_DE_REALISATION.md (P9.A pour la partie Android et Web).
