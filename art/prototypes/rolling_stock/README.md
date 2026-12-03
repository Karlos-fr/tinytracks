# Matériel roulant TinyTracks — générateur

Modèles originaux au style « jouet en briques », générés par `generate.py` (trimesh, numpy, versions épinglées de `tools/requirements-linux-assets.txt`). Les GLB produits sont versionnés dans `assets/models/` ; le script n'est relancé que lorsqu'un modèle change.

```sh
python art/prototypes/rolling_stock/generate.py assets/models
```

Chaque face garde ses propres sommets et sa normale (ombrage plat, arêtes vives du style brique) ; les GLB exportent ces normales.

Le script écrit aussi `rolling_stock.json` (cotes de chaque véhicule) dans le dossier de sortie ; ce descriptif n'est pas versionné tant que le jeu ne le lit pas.

## Véhicules (version du 2 décembre 2026)

| Fichier | Véhicule | Longueur | Centres des bogies |
|---|---|---|---|
| `loco_diesel.glb` | Locomotive diesel : nez court à chevrons, cabine, long capot à bande et ventilateurs, garde-corps en treillis | 28 studs (3,5 unités) | ±1,15 |
| `wagon_container.glb` | Wagon plat et conteneur rouge (conteneur dans un nœud séparé) | 28 studs (3,5 unités) | ±1,1 |
| `wagon_open.glb` | Wagon tombereau haut à montants | 24 studs (3 unités) | ±0,95 |
| `bogie.glb` | Bogie commun sans roues (longerons, boîtes d'essieu, ressorts, traverse, pivot), dessiné deux fois par véhicule | 0,66 unité | — |
| `wheelset.glb` | Essieu monté commun (axe, deux roues à boudin, repères de rotation), origine sur l'axe, dessiné quatre fois par véhicule et tourné autour de X en roulant | 0,22 unité | — |

- **Repère** : 1 unité = 8 studs, Y vers le haut, sol à Y = 0, dessus du rail à Y = 0,1, avant du véhicule vers -Z, origine au milieu des deux bogies.
- **Proportions** : caisse de 6 studs de large, écartement de 5 studs ; la bande de roulement repose sur le rail, le boudin descend de 0,016 unité côté intérieur.
- **Bogies** : deux essieux, roues à boudin, longerons extérieurs, boîtes d'essieu, ressorts, traverse centrale et pivot. Raylib fusionnant les nœuds d'un GLB au chargement, les caisses sont exportées **sans bogies** et un modèle commun `bogie.glb`, centré sur son pivot (origine au sol, axe vertical en X = 0, Z = 0), est dessiné à chaque centre de bogie avec l'orientation de la voie.
- **Nœuds** : `body.<matériau>`, `container.<matériau>` dans les caisses, `bogie_0.<matériau>` dans `bogie.glb` ; les phares utilisent un matériau émissif.
- **Contrôles du générateur** : maillages étanches et orientés, roues sur le rail, largeur hors tout bornée.

## Locomotive à vapeur et tender (N2.1, version du 4 décembre 2026)

Silhouette classique et jouet d'une petite locomotive à tender, dessinée pour le projet : chaudière ronde vert sapin cerclée de laiton, dôme et cheminée évasée en laiton, boîte à fumée graphite, cabine crème ouverte à l'arrière (façade du foyer et porte orangée visibles), toit vert, chasse-pierres rouge à barreaux, phare sur la boîte à fumée, tablier vert foncé bordé de laiton, traverses rouges et tampons. Aucune machine existante n'est reprise (ni plan, ni numéro, ni livrée identifiable). Mêmes repère, écartement (5 studs), largeur de caisse (6 studs) et hauteur de rail que la diesel.

| Fichier | Rôle | Cotes et pivot | Triangles (budget) |
|---|---|---|---|
| `loco_steam.glb` | Caisse de la locomotive sans roues ni bielles : longerons, tablier, chaudière, cylindres vert sapin cerclés de laiton, boîtes à tiroir, glissières de crosse, cabine, foyer | 24 studs (3 unités) hors tampons, origine au milieu de la longueur, au sol ; haut de cheminée 1,132, demi-largeur 0,461 (cylindres) | 6 300 (9 000) |
| `steam_tender.glb` | Tender : longerons extérieurs à boîtes d'essieu et ressorts, caisse à eau vert sapin à filets laiton, soute à charbon (blocs fixes), coffres, échelle | 16 studs (2 unités), origine au milieu, essieux à ±0,55, haut 1,023 | 2 804 (4 000) |
| `steam_driver_wheelset.glb` | Essieu moteur : roues rouges à 12 rayons, bandage sombre, contrepoids, bossage et maneton qui dépasse jusqu'au plan des bielles | rayon 0,16, origine sur l'axe ; dessiné trois fois, essieux à z = -0,40, 0,02 et 0,44, axe à y = 0,26 | 3 312 (4 000) |
| `steam_pony_wheelset.glb` | Essieu porteur avant (bissel), roues rouges à 8 rayons | rayon 0,09, origine sur l'axe ; z = -1,25, axe à y = 0,19 | 2 576 (3 000) |
| `steam_tender_wheelset.glb` | Essieu du tender, roues rouges à 10 rayons | rayon 0,11 (celui du wagon), origine sur l'axe | 2 816 (3 000) |
| `steam_coupling_rod.glb` | Bielle d'accouplement des trois manetons | origine au maneton du milieu, entraxe 0,42 de chaque côté, plan |x| = 0,355 | 180 (600) |
| `steam_connecting_rod.glb` | Bielle motrice | origine au maneton du milieu, longueur 0,62 vers l'avant (-Z), plan |x| = 0,385 | 124 (600) |
| `steam_crosshead.glb` | Crosse et tige de piston | origine à l'axe de la crosse, tige de 0,33 vers l'avant, plan |x| = 0,385 | 140 (600) |
| `steam_return_crank.glb` | Contre-manivelle | origine au maneton du milieu, bras jusqu'au point à 0,05 de l'axe, calé 90° en avance ; plan |x| = 0,405 | 100 (600) |
| `steam_eccentric_rod.glb` | Barre d'excentrique (distribution simplifiée) | origine à la contre-manivelle, longueur 0,45 vers l'avant ; plan |x| = 0,42 | 92 (600) |
| `steam_valve_rod.glb` | Tige de tiroir | origine à son articulation (y = 0,40), 0,47 vers l'avant ; plan |x| = 0,385 | 100 (600) |

- **Mécanisme** : manivelle de 0,07 ; manetons calés à 0° à droite et à 90° à gauche (angle a : point (y, z) = (r cos a, −r sin a), a croissant quand la locomotive avance) ; cylindres de rayon 0,07 entre z = −1,10 et −0,77, axe à la hauteur des essieux. Les pièces mobiles sont symétriques en X : le même modèle sert aux deux côtés, placé à ±|x|.
- **Châssis rigide** : le jeu oriente la caisse selon la corde entre les essieux moteurs avant et arrière ; l'essieu porteur suit la voie. Le générateur vérifie le gabarit balayé en courbe R40 (rayon 5) : 0,574 pour la locomotive et 0,441 pour le tender, sous la limite de 0,613 (face intérieure des poutres du pont à treillis, 0,663, moins la marge de 0,05).
- **Contrôles du générateur** : maillages étanches et orientés, budgets de triangles, largeur hors tout (0,922 < écartement + 0,3), hauteur sous celle de la diesel (1,178, gabarit des ponts), longueur hors tampons, bande de roulement des trois essieux sur le rail.
- **Couleurs** (couleur, métal, rugosité) : vert sapin `#1d4a35`, vert foncé `#143627`, laiton `#c9a03c` (0,7 ; 0,3), crème `#efe2bf`, rouge des roues `#b5262b`, bandage `#2b2e31`, acier des bielles `#a3a9b0` (0,75 ; 0,3), boîte à fumée `#303336`, charbon `#1b1c1e`, porte du foyer `#d8642a` ; le phare reprend le matériau émissif `light`.

## Trois nouveaux wagons (N3.2, version du 4 décembre 2026)

Wagons originaux dessinés pour le projet, couleurs jouet, sans reprise de wagon existant identifiable (ni plan, ni marquage, ni livrée). Tous mesurent 28 studs (3,5 unités) hors tampons et reposent sur les **mêmes bogies** (`bogie.glb`, centres à ±1,1) **et essieux** (`wheelset.glb`) que le wagon porte-conteneur : le jeu les place avec les mêmes cotes (`kWagonHalfLength`, `kWagonBogieOffset` de `src/simulation/train.hpp`). Même repère que les autres caisses, exportées sans bogies (fonction `underframe` commune : châssis, traverses de tête jaunes, tampons, attelages).

| Fichier | Wagon | Hauteur hors tout | Triangles de la caisse (budget) |
|---|---|---|---|
| `wagon_tank.glb` | Wagon-citerne : citerne jaune de rayon 0,28 et 2,9 de long, fonds bombés et quatre cerclages plus sombres, selles noires, dôme et couvercle métallique, plateforme, échelles de chaque côté, vannes de vidange | 1,133 | 3 200 (8 000) |
| `wagon_coal.glb` | Tombereau chargé de charbon : ridelles vertes de 0,42 à montants, bande haute, porte centrale, couche de charbon et 52 gaillettes posées sur une grille régulière (hauteur bombée au centre et inclinaison données par des formules fixes, aucun tirage aléatoire) | 0,937 | 5 724 (8 000) |
| `coach_passenger.glb` | Voiture de voyageurs : caisse crème à soubassement et filet rouges, six fenêtres par face, portes rouges d'extrémité vitrées à poignée, marchepieds, toit gris en deux étages avec aérateurs, soufflets d'intercirculation | 1,115 | 3 096 (8 000) |

- **Couleurs** (couleur, métal, rugosité) : citerne `#f2b705` et `#c98f00` (cerclages, fonds, dôme), tombereau `#3f8f3a` et `#2d6a2a` (montants), voiture crème `#f3e6c4`, rouge `#c4281c`, toit `#5b6168` ; charbon, métal, noir et vitres reprennent les rôles existants.
- **Contrôles du générateur** (`export_wagons`) : maillages étanches et orientés, budget de la caisse, largeur hors tout (< écartement + 0,3), hauteur sous celle de la diesel (1,178, gabarit des ponts), longueur hors tampons, roues des bogies sur le rail, caisse au-dessus des bogies.
- **Reproductibilité** : régénération complète avec numpy 2.3.5 et trimesh 4.11.1 sous Windows ; les GLB existants restent identiques octet pour octet, seuls les trois nouveaux fichiers sont ajoutés.

## Provenance et licence

Créations originales du projet, sous le même régime que le reste des ressources originales (voir `LICENSE`). L'allure générale et les couleurs de la diesel et des wagons s'inspirent des notices de montage publiques des sets LEGO 60052, 7939 et 60336, consultées comme référence visuelle : aucune notice, image, pièce, logo, numéro ni autocollant n'est repris ou versionné, et les modèles ne reproduisent pas les sets brique par brique. LEGO est une marque du groupe LEGO, qui ne parraine pas ce projet. La locomotive à vapeur, son tender et leurs pièces mobiles (N2.1), ainsi que le wagon-citerne, le tombereau chargé et la voiture de voyageurs (N3.2), sont des créations originales générées entièrement par `generate.py`, sans référence visuelle externe ni reprise d'une machine ou d'un wagon identifiable.

## Limites connues

Version de travail à améliorer : pas de texture, détails volontairement simplifiés. La distribution de la vapeur est simplifiée (contre-manivelle, barre d'excentrique et tige de tiroir, sans coulisse ni relevage). Depuis P6.B, le jeu attelle `wagon_container.glb` derrière la locomotive (bogies à ±1,1, 0,25 unité entre les tampons) ; `wagon_open.glb` n'est pas encore utilisé.
