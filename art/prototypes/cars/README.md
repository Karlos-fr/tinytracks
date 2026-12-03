# Voitures — générateur (P8.A3)

| Ressource | Valeur |
|---|---|
| Identifiants | `car_city`, `car_wagon`, `car_van`, `car_bus` (citadine, break, camionnette, bus), déclarés dans `simulation::kCarModels` (`src/simulation/traffic.hpp`) |
| Fichiers | `assets/models/car_<nom>_body.glb` (carrosserie, matière `body` blanche teintée par le jeu) et `assets/models/car_<nom>_trim.glb` (matières `glass`, `tire`, `hub`, `headlight` et `taillight` émissives, `bumper`) ; 432 triangles par voiture, 488 pour le bus |
| Origine | modèles originaux TinyTracks produits par `generate.py` (trimesh, numpy, versions épinglées de `tools/requirements-linux-assets.txt`) ; aucune géométrie externe |
| Paramètres | table `CARS` en tête de `generate.py` : longueur, largeur, bas de caisse, ceinture, toit, étendue de l'habitacle, rayon des roues, pente du capot. Encombrements hors tout : citadine 1,36 × 0,84, break 1,66 × 0,88, camionnette 1,76 × 0,92, bus 2,56 × 0,98 (longueurs reprises par `kCarModels`) |
| Licence | modèles 3D originaux : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; le script générateur relève de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Repère** : 1 unité = 64 mm, Y vers le haut, roues posées à Y = 0, origine au centre, avant vers -Z comme les locomotives.
- **Couleurs** : la carrosserie est blanche dans le GLB ; le jeu la multiplie par l'une des sept couleurs jouets de `kCarColors`. Les détails ne sont jamais teintés.
- **Contrôles du générateur** : pose au sol, budget de 1 500 triangles, longueur hors tout égale à la table à 0,07 près, largeur inférieure à la moitié de la chaussée de 2 voies.

Reproduction, depuis la racine du dépôt :

```sh
python art/prototypes/cars/generate.py assets/models
```
