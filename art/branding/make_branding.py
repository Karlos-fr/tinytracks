#!/usr/bin/env python3
"""@file make_branding.py
@brief Produit, à partir des trois sources 1024 × 1024 de art/branding/sources, les fichiers de
       marque distribués : logo détouré de l'écran de chargement, icône de fenêtre, icône .ico de
       l'exécutable Windows, icônes du lanceur Android (classiques et adaptatives) et icônes de la
       page Web. Traitement déterministe (aucun hasard), versions épinglées dans
       tools/requirements-branding.txt.

Usage, depuis la racine du dépôt :
    python art/branding/make_branding.py            # réécrit les fichiers versionnés
    python art/branding/make_branding.py --check    # vérifie qu'ils sont à jour, octet pour octet
"""
import argparse
import filecmp
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

# Racine du dépôt : art/branding/ est à deux niveaux sous elle.
REPO = Path(__file__).resolve().parents[2]
SOURCES = REPO / 'art' / 'branding' / 'sources'

# Couleur crème de la tuile des sources (médiane mesurée au centre de icon_loco.png) : fond de
# l'icône adaptative Android et de l'icône Apple, pour que toutes les tuiles se ressemblent.
TILE_CREAM = (253, 240, 214)

# Largeur du logo de l'écran de chargement, en pixels : dessiné à 420 px de large pour une
# fenêtre de 600 px de haut et jusqu'à deux fois plus grand sur les grands écrans.
LOGO_WIDTH = 720

# Tailles de l'icône .ico de l'exécutable Windows, en pixels.
ICO_SIZES = [16, 24, 32, 48, 64, 128, 256]

# Tailles de la favicon de la page Web, en pixels.
FAVICON_SIZES = [16, 32, 48]

# Densités Android : dossier mipmap et facteur d'échelle (1 dp = facteur pixels).
ANDROID_DENSITIES = [('mdpi', 1.0), ('hdpi', 1.5), ('xhdpi', 2.0), ('xxhdpi', 3.0), ('xxxhdpi', 4.0)]

# Icône adaptative Android : calque de 108 dp dont seul le disque central de 66 dp est sûr de
# rester visible quel que soit le masque du lanceur.
ADAPTIVE_CANVAS_DP = 108
ADAPTIVE_SAFE_DP = 66


def load_rgba(name):
    """@brief Ouvre une source en RGBA, valeurs entières 0-255.
    @param name Nom du fichier dans art/branding/sources.
    @return Tableau numpy float64 de forme (hauteur, largeur, 4).
    """
    return np.asarray(Image.open(SOURCES / name).convert('RGBA')).astype(np.float64)


def to_image(rgba):
    """@brief Convertit un tableau RGBA flottant en image Pillow 8 bits.
    @param rgba Tableau (hauteur, largeur, 4) de valeurs 0-255.
    @return Image RGBA.
    """
    return Image.fromarray(np.clip(np.rint(rgba), 0, 255).astype(np.uint8), 'RGBA')


def resize(image, size):
    """@brief Réduit une image RGBA en alpha prémultiplié (pas de liseré sombre ni clair).
    @param image Image RGBA source.
    @param size Taille (largeur, hauteur) visée, en pixels.
    @return Image RGBA réduite par filtre de Lanczos.
    """
    return image.convert('RGBa').resize(size, Image.Resampling.LANCZOS).convert('RGBA')


def tile_icon():
    """@brief Rend transparents les coins blancs extérieurs à la tuile arrondie de icon_loco.png.

    Les pixels presque blancs et neutres reliés au bord de l'image forment l'extérieur ; le
    masque est adouci d'un pixel pour garder un bord anticrénelé.
    @return Image RGBA 1024 × 1024 : locomotive sur tuile crème, coins transparents.
    """
    rgba = load_rgba('icon_loco.png')
    rgb = rgba[:, :, :3]
    whitish = (rgb.min(axis=2) >= 249.0) & (rgb.max(axis=2) - rgb.min(axis=2) <= 4.0)
    labels, _ = ndimage.label(whitish)
    border = np.unique(np.concatenate([labels[0], labels[-1], labels[:, 0], labels[:, -1]]))
    outside = np.isin(labels, border[border > 0])
    alpha = ndimage.gaussian_filter(1.0 - outside.astype(np.float64), sigma=1.0)
    rgba[:, :, 3] = np.clip(alpha, 0.0, 1.0) * 255.0
    return to_image(rgba)


def wordmark_cutout():
    """@brief Détoure le logo complet (locomotive et « TinyTracks ») de sa tuile crème.

    Le fond de la tuile, légèrement dégradé, est reconstitué sous le dessin à partir des pixels
    libres voisins ; l'opacité croît avec l'assombrissement par rapport à ce fond, et la couleur est
    décontaminée (I = a·F + (1 − a)·fond) : l'ombre douce reste une ombre semi-transparente.
    Conçu pour le fond crème de l'écran de chargement : sur un fond sombre, l'ombre décontaminée
    paraîtrait claire.
    @return Image RGBA recadrée sur le dessin, LOGO_WIDTH pixels de large.
    """
    rgba = load_rgba('logo_05_wordmark.png')
    # Bande utile : le dessin occupe y 395-650 ; la marge garde l'ombre et laisse hors du cadre
    # les biseaux de la tuile (x < 12 et x > 1006).
    band = rgba[372:676, 12:1006, :3]
    reference = np.median(band[:16].reshape(-1, 3), axis=0)
    # Seuil haut : le vignetage des bords de la tuile (écart de 15 à 25) reste du fond.
    content = np.abs(band - reference).max(axis=2) > 40.0
    content = ndimage.binary_dilation(content, iterations=18)
    # Fond de la tuile : hors du dessin, l'image elle-même (opacité nulle) ; sous le dessin,
    # convolution normalisée des pixels libres voisins, au plus petit rayon qui en trouve assez
    # (la cabine de la locomotive est bien plus large que les lettres).
    free = (~content).astype(np.float64)
    background = band.copy()
    pending = content.copy()
    for sigma in (8.0, 24.0, 64.0, 160.0):
        weight = ndimage.gaussian_filter(free, sigma=sigma)
        ready = pending & (weight > 0.15) if sigma < 160.0 else pending
        for channel in range(3):
            blurred = ndimage.gaussian_filter(band[:, :, channel] * free, sigma=sigma)
            background[:, :, channel][ready] = blurred[ready] / np.maximum(weight[ready], 1e-9)
        pending &= ~ready
    # Seul l'assombrissement compte : les reflets clairs de la tuile (biseau, halo sous le texte)
    # disparaissent au lieu de laisser un voile plus clair que le fond du jeu.
    darkening = np.clip(background - band, 0.0, None).max(axis=2)
    alpha = np.clip((darkening - 5.0) / 18.0, 0.0, 1.0)
    # Les petits reflets blancs enfermés dans le dessin restent opaques ; les contre-formes des
    # lettres, bien plus grandes, restent transparentes.
    opaque = alpha > 0.5
    holes, count = ndimage.label(ndimage.binary_fill_holes(opaque) & ~opaque)
    sizes = ndimage.sum(np.ones_like(alpha), holes, index=np.arange(1, count + 1))
    small = np.isin(holes, np.arange(1, count + 1)[sizes < 400])
    alpha[small] = 1.0
    safe = np.maximum(alpha, 1e-3)[:, :, None]
    color = np.clip(background + (band - background) / safe, 0.0, 255.0)
    color[small] = band[small]
    out = np.dstack([color, alpha * 255.0])
    out[alpha <= 0.0, :3] = 0.0
    rows = np.where(alpha.max(axis=1) > 0.02)[0]
    cols = np.where(alpha.max(axis=0) > 0.02)[0]
    pad = 6
    top, bottom = max(rows[0] - pad, 0), min(rows[-1] + pad + 1, out.shape[0])
    left, right = max(cols[0] - pad, 0), min(cols[-1] + pad + 1, out.shape[1])
    cropped = to_image(out[top:bottom, left:right])
    height = round(cropped.height * LOGO_WIDTH / cropped.width)
    return resize(cropped, (LOGO_WIDTH, height))


def adaptive_foreground(size):
    """@brief Place la locomotive détourée dans le calque avant d'une icône adaptative Android.

    La boîte englobante de la locomotive et de son ombre est inscrite dans le disque sûr de
    66 dp, centrée sur le calque de 108 dp.
    @param size Côté du calque en pixels (108 dp à la densité visée).
    @return Image RGBA carrée, fond transparent.
    """
    loco = Image.open(SOURCES / 'icon_loco_transparent.png').convert('RGBA')
    box = loco.getchannel('A').point(lambda value: 255 if value > 8 else 0).getbbox()
    loco = loco.crop(box)
    diagonal = (loco.width ** 2 + loco.height ** 2) ** 0.5
    scale = size * ADAPTIVE_SAFE_DP / ADAPTIVE_CANVAS_DP / diagonal
    target = (max(1, round(loco.width * scale)), max(1, round(loco.height * scale)))
    canvas = Image.new('RGBA', (size, size), (0, 0, 0, 0))
    canvas.alpha_composite(resize(loco, target),
                           ((size - target[0]) // 2, (size - target[1]) // 2))
    return canvas


def save_png(image, path):
    """@brief Enregistre un PNG compressé, sans métadonnée variable.
    @param image Image à écrire.
    @param path Chemin de destination ; les dossiers sont créés.
    @return Aucun.
    """
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path, format='PNG', optimize=True)


def build(root):
    """@brief Écrit tous les fichiers de marque sous une racine de dépôt.
    @param root Racine où écrire (le dépôt, ou un dossier temporaire pour --check).
    @return Chemins relatifs des fichiers écrits.
    """
    written = []

    def emit(relative, writer):
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        writer(path)
        written.append(relative)

    tile = tile_icon()
    # Écran de chargement et icône de fenêtre du bureau (assets distribués).
    emit('assets/branding/logo_wordmark.png', lambda p: save_png(wordmark_cutout(), p))
    emit('assets/branding/icon_window.png', lambda p: save_png(resize(tile, (128, 128)), p))
    # Exécutable Windows : chaque taille est réduite depuis la source, sans passer par 256.
    ico_frames = [resize(tile, (size, size)) for size in ICO_SIZES]
    emit('platforms/windows/tinytracks.ico',
         lambda p: ico_frames[-1].save(p, format='ICO', sizes=[(s, s) for s in ICO_SIZES],
                                       append_images=ico_frames[:-1]))
    # Android : icône classique (API 24-25) et calque avant de l'icône adaptative (API 26+).
    for density, factor in ANDROID_DENSITIES:
        legacy = round(48 * factor)
        layer = round(ADAPTIVE_CANVAS_DP * factor)
        emit(f'platforms/android/src/main/res/mipmap-{density}/ic_launcher.png',
             lambda p, n=legacy: save_png(resize(tile, (n, n)), p))
        emit(f'platforms/android/src/main/res/mipmap-{density}/ic_launcher_foreground.png',
             lambda p, n=layer: save_png(adaptive_foreground(n), p))
    color = '#{:02X}{:02X}{:02X}'.format(*TILE_CREAM)
    emit('platforms/android/src/main/res/values/ic_launcher_background.xml',
         lambda p: p.write_text(
             '<?xml version="1.0" encoding="utf-8"?>\n'
             '<!-- Couleur crème de la tuile du logo, fond de l\'icône adaptative.\n'
             '     Fichier produit par art/branding/make_branding.py. -->\n'
             '<resources>\n'
             f'    <color name="ic_launcher_background">{color}</color>\n'
             '</resources>\n', encoding='utf-8', newline='\n'))
    # Page Web : favicon multi-tailles et icône Apple opaque (iOS remplit la transparence en noir).
    favicon_frames = [resize(tile, (size, size)) for size in FAVICON_SIZES]
    emit('platforms/web/branding/favicon.ico',
         lambda p: favicon_frames[-1].save(p, format='ICO',
                                           sizes=[(s, s) for s in FAVICON_SIZES],
                                           append_images=favicon_frames[:-1]))
    apple = Image.new('RGBA', tile.size, TILE_CREAM + (255,))
    apple.alpha_composite(tile)
    emit('platforms/web/branding/apple-touch-icon.png',
         lambda p: save_png(resize(apple, (180, 180)).convert('RGB'), p))
    return written


def main():
    """@brief Point d'entrée : génère ou vérifie les fichiers de marque.
    @return Code de sortie du processus (0 si tout est à jour ou écrit).
    """
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--check', action='store_true',
                        help='compare une génération fraîche aux fichiers versionnés')
    args = parser.parse_args()
    if not args.check:
        for relative in build(REPO):
            print(relative, (REPO / relative).stat().st_size, 'octets')
        return 0
    with tempfile.TemporaryDirectory() as scratch:
        stale = [relative for relative in build(Path(scratch))
                 if not (REPO / relative).is_file()
                 or not filecmp.cmp(Path(scratch) / relative, REPO / relative, shallow=False)]
    for relative in stale:
        print('Fichier de marque périmé :', relative, file=sys.stderr)
    return 1 if stale else 0


if __name__ == '__main__':
    sys.exit(main())
