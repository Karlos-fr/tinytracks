# Supports automatiques bois et laiton — générateur (P6.E)

Éléments empilables des supports posés automatiquement sous chaque raccord de voie en hauteur. Modèles originaux au style jouet en bois : poteaux octogonaux en bois miel, pieds en bois foncé, bagues de laiton, traverse porteuse en bois miel boulonnée de laiton. L'idée générale (un pied, une colonne réglable par empilement, une traverse porteuse, deux colonnes encadrant la voie, une colonne par raccord) s'inspire du principe des supports de voie pour trains en briques. Aucune forme, aucun nom ni visuel de marque n'est repris.

Les GLB sont versionnés dans `assets/models/`. Le script n'est relancé que si un élément ou la règle de composition change.

## Reproduction

Depuis la racine du dépôt, avec les versions épinglées de `tools/requirements-linux-assets.txt` (numpy 2.3.5, trimesh 4.11.1, scipy 1.17.0, shapely 2.1.2 ; ni VTK ni Pillow) :

```sh
python art/prototypes/supports/generate.py assets/models
```

Le script vérifie d'abord la règle de composition pour chaque hauteur de 1 à 320 plaques. Pour chaque élément, il vérifie ensuite que les maillages sont étanches, orientés et de volume positif, que la hauteur est exacte (de y = 0 à la hauteur nominale), que l'empreinte au sol est respectée et que l'élément compte moins de 600 triangles. Il exporte enfin le GLB et contrôle ses bornes après relecture. Aucun hasard n'intervient : deux générations successives produisent des fichiers identiques octet pour octet.

## Repère et unités

- 1 unité = 64 mm = 8 studs ; 1 plaque = 0,05 unité (3,2 mm) ; étage standard = 40 plaques (2 unités, 12,8 cm).
- **Origine de chaque élément : au milieu de l'axe de la voie, au bas de l'élément.** Y vers le haut, X perpendiculaire à la voie, voie le long de Z. Les deux colonnes sont en X = ±0,625 (entraxe de 10 studs, 1,25 unité). Elles sont **dans le même GLB** pour limiter les appels de dessin.
- Pose en jeu : placer chaque élément à la position (x, z) du raccord, à l'altitude `base × 0,05`, tourné autour de Y pour que Z local suive la direction de la voie au raccord. Le support est symétrique en X et en Z, donc le sens de la voie n'a pas d'importance.
- Le dessus de la traverse porteuse (ou de la cale basse la plus haute) est à `H × 0,05`. C'est exactement le dessous des traverses d'une voie posée à H plaques : `defaults.sleeper_*` du catalogue, traverses de 1 unité de long dont le dessous est à y = 0 dans le repère de la pièce.

## Éléments

| Fichier | Hauteur | Contenu | Matières | Triangles |
|---|---|---|---|---|
| `support_foot.glb` | 2 plaques (0,10) | deux pieds octogonaux (0,30 sur plats, 0,06 de haut, chanfrein supérieur) et deux bagues de laiton (0,22 sur plats) | `wood_dark`, `brass` | 176 |
| `support_column_storey.glb` | 40 plaques (2,00) | deux poteaux octogonaux (0,18 sur plats) ; une bague de laiton (0,21 sur plats, 0,03 de haut) centrée à 38 plaques au-dessus de la base, soit à l'altitude absolue 40 k (niveau de chaque étage) | `wood`, `brass` | 112 |
| `support_column.glb` | 4 plaques (0,20) | deux poteaux octogonaux de même section, sans décor | `wood` | 56 |
| `support_shim.glb` | 1 plaque (0,05) | deux tronçons de poteau d'une plaque | `wood` | 56 |
| `support_cap.glb` | 2 plaques (0,10) | deux bagues de laiton sous la traverse (0,035 de haut) ; traverse porteuse chanfreinée de 1,52 × 0,07 × 0,22 (X × Y × Z), dessus à 0,10 ; quatre têtes de boulons hexagonales (0,046 sur plats, saillie 0,01) sur les faces avant et arrière, au droit des poteaux | `wood`, `brass`, `brass_dark` | 260 |
| `support_block.glb` | 1 plaque (0,05) | variante basse : planche chanfreinée de 1,52 × 0,05 × 0,22 et quatre petits boulons (0,032 sur plats) | `wood`, `brass_dark` | 172 |

Les poteaux ont des extrémités planes et une section identique dans `support_column_storey`, `support_column` et `support_shim`. Leur empilement donne donc un poteau continu, sans joint visible, quelle que soit la composition. Toutes les matières sont ombrées à plat : chaque face a ses propres sommets et les normales sont exportées, comme `facet` dans `art/prototypes/p203`. Les solides sont des enveloppes convexes, donc étanches avant ce dédoublement. Un élément compte un nœud par matière, soit au plus trois appels de dessin.

### Matières (palette commune avec le pont P6.F)

| Matière glTF | Couleur | Métal | Rugosité | Usage |
|---|---|---|---|---|
| `wood` | #c9a27e | 0 | 0,7 | poteaux, traverse porteuse, cales basses |
| `wood_dark` | #a8784f | 0 | 0,7 | pieds |
| `brass` | #d9a957 | 0,8 | 0,35 | bagues |
| `brass_dark` | #a87a3e | 0,8 | 0,45 | têtes de boulons |

## Règle de composition

Fonction pure `compose(height)` de `generate.py`, à reprendre à l'identique en C++. Pour une hauteur H en plaques, elle renvoie la liste ordonnée, du bas vers le haut, des couples (élément, base en plaques) :

1. **H ≤ 0** : aucun élément.
2. **1 ≤ H ≤ 3** : H fois `support_block`, aux bases 0, 1, …, H − 1 (pile de planches, sans colonne).
3. **H ≥ 4** : `support_foot` à la base 0. On pose ensuite R = H − 4 et on empile à partir de la base 2, dans cet ordre :
   - `R / 40` (division entière) éléments `support_column_storey`, de 40 plaques chacun ;
   - `(R mod 40) / 4` éléments `support_column`, de 4 plaques chacun ;
   - `R mod 4` éléments `support_shim`, d'une plaque chacun.

   Chaque base est la base précédente plus la hauteur de l'élément précédent. On termine par `support_cap` à la base H − 2.

Exemples : H = 4 → pied (0), traverse (2) ; H = 12 → pied (0), 2 colonnes (2, 6), traverse (10) ; H = 40 → pied, 9 colonnes (2 à 34), 0 cale, traverse (38) ; H = 45 → pied, 1 étage (2), 0 colonne, 1 cale (42), traverse (43) ; H = 80 → pied, 1 étage (2), 9 colonnes (42 à 74), traverse (78).

Propriétés vérifiées par calcul pour **chaque** H de 1 à 320 (`verify_composition`) : la pile est jointive et commence à 0, la somme des hauteurs vaut H exactement, et le dessus du dernier élément est à H × 0,05. Toutes les hauteurs des raccords de rampe (multiples de 4) se composent sans cale. Une pile compte au plus 20 éléments (H = 283 et H = 319) et 18 éléments pour H = 320. La règle reste valable au-delà de 320 plaques, mais elle n'est vérifiée que jusque-là. Une bague de laiton n'apparaît qu'à partir d'un élément d'étage entier (H ≥ 44) ; les hauteurs 42 et 43, qui dépassent pourtant 40 plaques, n'en ont pas.

## Empreinte au sol

Commune à tous les éléments, dans le repère du support : **X ∈ [−0,775 ; 0,775], Z ∈ [−0,15 ; 0,15]**. La limite en X vient des pieds (0,625 + 0,15) et celle en Z des pieds (0,15 sur plats). La traverse et les boulons restent dans X ±0,76, Z ±0,12. L'empreinte déborde donc de 0,275 unité de chaque côté au-delà des traverses de voie (X ±0,5). Le long de la voie, elle est plus étroite que la traverse de raccord (Z ±0,125 pour une traverse entière), sauf les pieds (±0,15). Le volume occupé est le prisme de cette empreinte, du sol jusqu'à H × 0,05. Les poteaux seuls occupent X ∈ ±[0,535 ; 0,715], Z ±0,09 (±0,105 aux bagues).

## Raccords en pente

La traverse porteuse est horizontale. Au raccord entre deux rampes, les deux demi-traverses sont inclinées à 10 % (mesuré sur `ramp.glb` : dessous à y = −0,0005 au plan du port, 0,188 au pied de la demi-traverse haute de la rampe inférieure). Sur la profondeur de la traverse porteuse (Z ±0,11), le dessous de la demi-traverse aval pénètre donc la traverse porteuse d'au plus 0,011 unité (0,7 mm). Côté amont, un jour d'au plus 0,011 unité reste visible. Ce défaut est jugé acceptable à l'œil ; à revoir si un support incliné est souhaité. Au raccord rampe-droit et sur les droits, le contact est exact.

## Style tb (briques grises)

Seconde modélisation des mêmes éléments, plus proche des supports de voie en briques : plastique gris bleuté foncé, accents gris clair, colonnes en assises octogonales, pied en plaque, bras porteur sur connecteurs. Inspiration géométrique seulement : aucun nom, logo, marquage, tenon ni visuel de marque n'est repris (pas de tenons, décision antérieure du propriétaire).

```sh
python art/prototypes/supports/generate.py --style tb assets/models
```

**Remplacement direct** : mêmes six éléments, mêmes suffixes avec le préfixe `support_tb_`, mêmes origines et repères, mêmes hauteurs en plaques, donc **même règle `compose`** et même pose. Le code n'a qu'à changer le préfixe des fichiers. Le générateur applique au style tb toutes les vérifications ci-dessus (composition 1 à 320, étanchéité, hauteur exacte, empreinte commune, moins de 600 triangles, relecture) et vérifie en plus que la boîte englobante de chaque élément tb est incluse dans celle de l'élément bois homologue. L'empreinte englobante est donc la même (X ±0,775, Z ±0,15), atteinte par les plaques carrées du pied. Le dessus du bras porteur est à H × 0,05 comme la traverse bois.

| Fichier | Contenu | Matières | Triangles |
|---|---|---|---|
| `support_tb_foot.glb` | deux plaques carrées de 0,30 × 0,05 (1 plaque), puis une assise octogonale d'1 plaque | `plastic_dark` | 144 |
| `support_tb_column_storey.glb` | deux colonnes de dix assises de 4 plaques | `plastic_dark` | 560 |
| `support_tb_column.glb` | deux assises de 4 plaques | `plastic_dark` | 56 |
| `support_tb_shim.glb` | deux assises d'1 plaque | `plastic_dark` | 56 |
| `support_tb_cap.glb` | deux connecteurs octogonaux gris clair (0,21 sur plats, 1 plaque) ; bras porteur de 1,45 × 0,05 × 0,22 (dessus à 0,10) ; deux bouchons gris clair aux bouts (X ±0,72 à ±0,76, Z ±0,114) | `plastic_dark`, `plastic_light` | 220 |
| `support_tb_block.glb` | plaque chanfreinée de 1,52 × 0,05 × 0,22 | `plastic_dark` | 44 |

**Assises** : une brique réelle fait 3 plaques, mais les éléments communs font 4 plaques (colonne), 40 (étage) et 1 (cale), et la base des colonnes vaut toujours 2 + 4k plaques. Des joints tous les 3 plaques ne pourraient pas tomber au même endroit dans un GLB partagé. Le style tb dessine donc **une assise par élément de 4 plaques** (dix par étage, une par cale) : chaque assise est un tronc octogonal (0,168 sur plats en bas, 0,18 en haut, 28 triangles), et le ressaut de 0,006 au-dessus de chaque assise marque le joint. L'empilement est régulier quelle que soit la composition, joint d'étage compris, et seules les cales finales (au plus trois) donnent des assises d'une plaque juste sous le bras porteur, comme des plaques de calage. Des joints plus fins (chanfreins) dépasseraient le budget de 600 triangles de l'élément d'étage.

| Matière glTF | Couleur | Métal | Rugosité | Usage |
|---|---|---|---|---|
| `plastic_dark` | #595d60 | 0 | 0,45 | pieds, assises, bras porteur, cales basses |
| `plastic_light` | #a0a5a9 | 0 | 0,45 | connecteurs et bouchons du bras porteur |

Différences assumées avec la variante bois : pas de bague d'étage (budget), pas de boulons ; empreinte réelle du pied carrée (0,30 × 0,30) au lieu d'octogonale, dans la même boîte englobante.

## Licence et provenance

| Ressource | Identifiant | Origine | Paramètres |
|---|---|---|---|
| `support_foot.glb`, `support_column_storey.glb`, `support_column.glb`, `support_shim.glb`, `support_cap.glb`, `support_block.glb` | `support.foot`, `support.column_storey`, `support.column`, `support.shim`, `support.cap`, `support.block` (identifiants proposés, pas encore dans un catalogue) | modèles originaux TinyTracks produits par `generate.py` (fonctions `element`, `post`, `block`, `bolt`) ; aucune géométrie externe | constantes en tête de `generate.py` (`PLATE`, `POST_X`, `POST_ACROSS`, `FOOT_ACROSS`, `RING_ACROSS`, `BEAM_HALF_X`, `BEAM_HALF_Z`, `ELEMENT_PLATES`, `PALETTE`) |
| `support_tb_foot.glb`, `support_tb_column_storey.glb`, `support_tb_column.glb`, `support_tb_shim.glb`, `support_tb_cap.glb`, `support_tb_block.glb` | `support_tb.foot`, `support_tb.column_storey`, `support_tb.column`, `support_tb.shim`, `support_tb.cap`, `support_tb.block` (identifiants proposés, pas encore dans un catalogue) | modèles originaux TinyTracks produits par `generate.py --style tb` (fonctions `element_tb`, `course`, `post`, `block`) ; inspiration géométrique des supports de voie en briques, aucune géométrie, aucun nom ni visuel externe | mêmes constantes, plus `TB_COURSE_PLATES`, `TB_POST_ACROSS`, `TB_POST_BOTTOM`, `TB_FOOT_HALF`, `TB_COLLAR_ACROSS` |

Modèles 3D originaux : hors de la concession PolyForm Noncommercial, droits réservés comme les autres modèles du dépôt (voir `LICENSE`). Le script générateur relève de PolyForm Noncommercial 1.0.0. Aucune attribution tierce.

## Limites

- Le placement automatique en jeu, les collisions avec les voies inférieures et la recette en jeu restent à faire en P6.E, après P6.C. Les supports ne sont dans aucun catalogue.
- Aperçus contrôlés uniquement avec un rendu orthographique hors moteur, et non dans Raylib.
