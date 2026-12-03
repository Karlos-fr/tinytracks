# Décors — générateur (P8.A1, P8.B2)

## Sapin de Noël lumineux

| Ressource | Valeur |
|---|---|
| Identifiant | `decor.xmas_tree` (famille `decor` du catalogue `assets/rail_catalog.json`) |
| Fichier | `assets/models/decor_xmas_tree.glb` (1 912 triangles ; matières `pot`, `gold`, `trunk`, `leaf`, `leaf_dark`, `star` émissive, `wire`, `switch`, `button`) |
| Origine | modèle original TinyTracks produit par `generate.py` (trimesh, numpy, versions épinglées de `tools/requirements-linux-assets.txt`) ; aucune géométrie externe |
| Paramètres | constantes en tête de `generate.py` : pot de 0,36 de haut, quatre étages de feuillage (`TIERS`), étoile à 2,48, spirale de guirlande de 0,62 à 2,18 sur 3,25 tours, 40 ampoules, boîtier en (1,2 ; 0) |
| Licence | modèle 3D original : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`) ; le script générateur relève de PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Repère** : 1 unité = 64 mm, Y vers le haut, sol à Y = 0, origine au centre du pot. Hauteur hors tout 2,7 unités (environ 17 cm), portée 1,30 depuis l'axe (boîtier compris).
- **Ampoules** : elles ne sont pas dans le GLB. `generate.py --catalog assets/rail_catalog.json` écrit dans le catalogue leurs 40 positions (`lights.bulbs`, régulières sur la spirale qui porte le fil), le centre du boîtier (`lights.switch`), l'empreinte au sol (octogone de rayon 1,45) et la hauteur. Le jeu lit ces données, place les ampoules selon la pose du sapin et les colore à chaque image (`world/garland` : automatique, arc-en-ciel, chenillard, scintillement, respiration, alternance).
- **Boîtier** : posé au sol hors du feuillage, du côté +X, relié au pot par le câble ; un clic dessus change l'effet de la guirlande (`railway/decor`, zone de clic de 0,3 unité).
- **Contrôles du générateur** : pose au sol, budget de 3 000 triangles, modèle contenu dans son empreinte, ampoules sous l'étoile et dans la portée du feuillage.

Reproduction, depuis la racine du dépôt :

```sh
python art/prototypes/decor/generate.py assets/models --catalog assets/rail_catalog.json
```

## Lampadaire (P8.B2)

| Ressource | Valeur |
|---|---|
| Identifiant | `decor.street_lamp` (famille `decor` du catalogue `assets/rail_catalog.json`) |
| Fichier | `assets/models/decor_street_lamp.glb` (330 triangles ; matières `iron` vert sapin, `brass`, `glass` émissive) |
| Origine | modèle original TinyTracks produit par `generate.py` (même script que le sapin) ; aucune géométrie externe |
| Paramètres | constantes `LAMP_*` de `generate.py` : pied octogonal, mât jusqu'à 2,4, trois bagues dorées, lanterne vitrée de 2,44 à 2,78, toit pyramidal et fleuron ; hauteur hors tout 3,05 ; empreinte octogonale de rayon 0,5 |
| Licence | comme le sapin : modèle 3D original hors de la concession PolyForm Noncommercial ; script sous PolyForm Noncommercial 1.0.0 ; aucune attribution tierce |

- **Lumière** : elle n'est pas dans le GLB. `generate.py --catalog` écrit le centre de la lanterne (`night_lights`) ; la nuit, le jeu l'allume (lumière orangée et halo) et pose une flaque de lumière ronde au sol (`rendering/vehicle_lights`).
- Le décor n'a pas de guirlande : `lights` est facultatif depuis P8.B2.
