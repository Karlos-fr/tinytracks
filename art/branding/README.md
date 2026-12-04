# Logo et icône de TinyTracks

Sources du logo et de l'icône choisis par le propriétaire le 4 décembre 2026, et script qui en tire les fichiers distribués. Le logo complet sert à l'écran de chargement du jeu et à la page Web ; la locomotive seule sert d'icône (exécutable et fenêtre Windows, lanceur Android, favicon).

## Ressources

| Identifiant | Fichier source | Contenu |
|---|---|---|
| `logo_wordmark` | `sources/logo_05_wordmark.png` (1024 × 1024, RGB) | Locomotive à vapeur jouet vert sapin suivie du mot « TinyTracks » (« Tiny » sauge, « Tracks » corail) sur une tuile crème arrondie |
| `icon_loco` | `sources/icon_loco.png` (1024 × 1024, RGB) | La même locomotive seule, tournée vers la droite, sur la même tuile crème ; coins extérieurs blancs |
| `icon_loco_transparent` | `sources/icon_loco_transparent.png` (1024 × 1024, RGBA) | La même locomotive, même cadrage, sur fond transparent avec ombre semi-transparente |

Empreintes SHA-256 des sources, inchangées depuis leur génération :

- `logo_05_wordmark.png` : `eae559ea91266e4dbf7460a15e752f60ff4437bf6eef058fce0aae76c2d3145f`
- `icon_loco.png` : `512e0a3eedc8c59450cd5cb852559b65fbdea97929d62d513c03e48fd5cd4746`
- `icon_loco_transparent.png` : `1b0efbbfc2b41fcef62348b46608d6a06b8de844c547660b2ef9e1cc4cba1f7d`

## Origine

Images générées le 4 décembre 2026 avec l'outil de génération d'images (`image_generation`, « ImageGen ») de la CLI Codex, pour TinyTracks, sans image de référence externe : le logo à partir du texte seul, l'icône à partir du logo choisi, la variante transparente à partir de l'icône. Les rendus de l'icône, produits en 1254 × 1254, ont été rééchantillonnés en 1024 × 1024 par Pillow (Lanczos), canal alpha conservé pour la variante transparente. Prompts exacts :

**`logo_05_wordmark.png`** (concept 5 d'une série de six propositions) :

```text
Use case: logo-brand. Create ONE original TinyTracks toy-train game app-logo proposal, square 1024x1024 PNG. Cosy, chill and juicy: simple plump rounded shapes, warm pastel sage green, cream, honey pale gold, soft coral brick red, fir green, with gentle depth, soft highlights and satisfying candy-like toy material. Stylized low-poly-inspired illustration with softened edges, no photorealism. Centered large simple silhouette readable at 48 px; generous safe margin; a softly rounded-square tile filling almost the entire square canvas, solid or very gentle gradient, no surrounding mockup. No tiny details, no fine lines. Original design only, no imitation of any existing brand, game or toy manufacturer, no studs, no faces or anthropomorphic engines. No watermark. Concept 5: horizontal wordmark reading exactly 'TinyTracks', spelled T i n y T r a c k s, on one line across the center of a square cream rounded-square tile. Soft custom rounded bold typeface, generous thick strokes, 'Tiny' in sage green and 'Tracks' in soft coral. A small plump fir-green toy steam train with pale gold detail immediately to the left of the wordmark, aligned to the lettering. Wide lockup occupies most of canvas width, with ample clear space above/below. Gentle candy-like bevels and soft highlights, extremely legible exact text, no tagline, no extra letters. Single finished logo only.
```

**`icon_loco.png`** (référence : `logo_05_wordmark.png`, `transparent_background=false`) :

```text
Use case: logo-brand. Reference image: chosen TinyTracks wordmark, use as strict identity reference. Create matching APP ICON, square 1024x1024 PNG: the SAME locomotive from the left of reference, alone, facing right, enlarged and centered horizontally and vertically on the SAME cream rounded-square tile with softly beveled edges and white outer corners. Locomotive width 70-75% of canvas, generous margins. Preserve exact chubby shapes, three coral-red wheels with honey-yellow hubs, fir-green cab and cylindrical boiler, coral-red cab roof, honey-yellow chimney cap, boiler band, round front buffer face and cowcatcher, cream single cab window. Preserve toy's proportions and slight three-quarter view from reference, soft clay/candy 3D surfaces, soft studio highlights and contact shadow. Bold silhouette readable at 32px. Remove the entire TinyTracks wordmark. Absolutely no text, letters or fragments, no rails, no smoke, no extra props. Only locomotive and tile.
```

**`icon_loco_transparent.png`** (référence : l'icône sur tuile générée, `transparent_background=true`) :

```text
Use case: background-extraction. Edit target: the generated locomotive app icon. Remove ONLY the cream rounded-square tile and outer white background. Keep the exact same locomotive unchanged: same shapes, proportions, position, size, colors, highlights, three wheels, yellow hubs, cream window, facing right, soft clay/candy 3D finish. Same centered composition and 73% canvas-width locomotive. Fully transparent alpha background, no tile, no white or cream backdrop, no checkerboard drawn into image. Preserve subtle soft contact shadow using semitransparent pixels only. Absolutely no text, fragments, rails, smoke or extra props. Output square 1024x1024 PNG with true transparency.
```

## Fichiers produits

`make_branding.py` (Pillow, numpy et scipy, versions épinglées dans `tools/requirements-branding.txt`) écrit, sans hasard, les fichiers suivants :

| Fichier | Source | Traitement |
|---|---|---|
| `assets/branding/logo_wordmark.png` (720 × 203, RGBA) | `logo_wordmark` | Bande du dessin (y 372-676) ; dessin repéré par un écart au crème supérieur à 40 (le vignetage des bords de la tuile reste du fond), élargi de 18 px ; fond sous le dessin reconstitué par convolution normalisée des pixels libres voisins (rayons 8, 24, 64 puis 160 px) ; opacité selon l'assombrissement par rapport à ce fond (reflets clairs de la tuile retirés), petits reflets enfermés gardés opaques, couleurs décontaminées ; recadrage au dessin (marge 6 px), réduction en alpha prémultiplié (Lanczos). Fait pour le fond crème de l'écran de chargement |
| `assets/branding/icon_window.png` (128 × 128) | `icon_loco` | Coins blancs extérieurs à la tuile rendus transparents (zones blanches reliées au bord, bord adouci d'un pixel), réduction |
| `platforms/windows/tinytracks.ico` (16, 24, 32, 48, 64, 128, 256) | `icon_loco` | Même détourage, chaque taille réduite depuis la source |
| `platforms/android/src/main/res/mipmap-*/ic_launcher.png` (48 à 192 px) | `icon_loco` | Icône classique (API 24-25), même détourage |
| `platforms/android/src/main/res/mipmap-*/ic_launcher_foreground.png` (108 à 432 px) | `icon_loco_transparent` | Calque avant de l'icône adaptative : boîte de la locomotive et de son ombre inscrite dans le disque sûr de 66 dp, centrée sur 108 dp |
| `platforms/android/src/main/res/values/ic_launcher_background.xml` | — | Fond de l'icône adaptative : crème `#FDF0D6` mesuré sur la tuile |
| `platforms/web/branding/favicon.ico` (16, 32, 48) | `icon_loco` | Même détourage |
| `platforms/web/branding/apple-touch-icon.png` (180 × 180, opaque) | `icon_loco` | Tuile posée sur le crème `#FDF0D6` |

`platforms/android/src/main/res/mipmap-anydpi-v26/ic_launcher.xml` (écrit à la main) assemble l'icône adaptative ; `platforms/windows/tinytracks.rc` intègre l'icône à l'exécutable.

Reproduction et contrôle, depuis la racine du dépôt :

```sh
python -m pip install -r tools/requirements-branding.txt
python art/branding/make_branding.py           # réécrit les fichiers produits
python art/branding/make_branding.py --check   # code non nul si un fichier diffère octet pour octet
```

## Licence

Images originales générées pour le projet ; les droits éventuels appartiennent au propriétaire du projet. Conformément à `LICENSE`, les logos et autres assets non logiciels sont hors de la concession PolyForm Noncommercial 1.0.0 et leurs droits restent réservés, sauf désignation expresse ; aucune licence n'est accordée ici. La protection d'images produites par un outil de génération peut être limitée selon le droit applicable : le régime définitif (désignation éventuelle, marque) reste à décider par le propriétaire. Le script `make_branding.py` relève de la licence du code. Aucune ressource tierce ni attribution requise.
