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

## Provenance et licence

Créations originales du projet, sous le même régime que le reste des ressources originales (voir `LICENSE`). L'allure générale et les couleurs s'inspirent des notices de montage publiques des sets LEGO 60052, 7939 et 60336, consultées comme référence visuelle : aucune notice, image, pièce, logo, numéro ni autocollant n'est repris ou versionné, et les modèles ne reproduisent pas les sets brique par brique. LEGO est une marque du groupe LEGO, qui ne parraine pas ce projet.

## Limites connues

Version de travail à améliorer : pas de texture, détails volontairement simplifiés. Depuis P6.B, le jeu attelle `wagon_container.glb` derrière la locomotive (bogies à ±1,1, 0,25 unité entre les tampons) ; `wagon_open.glb` n'est pas encore utilisé.
