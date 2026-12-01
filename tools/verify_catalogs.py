#!/usr/bin/env python3
"""@file verify_catalogs.py
@brief Vérifie les catalogues JSON et génère leurs données C++ et une pseudo-locale.
"""

import argparse
import json
import re
import sys
from pathlib import Path


# Les identifiants et paramètres sont stables et indépendants de la langue.
KEY = re.compile(r'[a-z0-9_]+(?:\.[a-z0-9_]+)+\Z')
PARAMETER = re.compile(r'\{([A-Za-z_][A-Za-z0-9_]*)\}')
ACCENTS = str.maketrans('aeiouAEIOU', 'àéîôùÀÉÎÔÙ')


def unique_object(pairs):
    """Construit un objet JSON sans écraser les clés dupliquées.
    @param pairs Liste ordonnée des couples du parseur JSON.
    @return Dictionnaire sans doublon.
    """
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'Clé dupliquée : {key}')
        result[key] = value
    return result


def parameters(text):
    """Extrait les paramètres nommés et refuse les accolades non reconnues.
    @param text Texte de traduction.
    @return Ensemble des paramètres.
    """
    remainder = PARAMETER.sub('', text)
    if '{' in remainder or '}' in remainder:
        raise ValueError(f'Accolade ou paramètre invalide : {text}')
    return set(PARAMETER.findall(text))


def parse_catalog(data):
    """Valide le schéma plat d'un catalogue JSON UTF-8.
    @param data Texte JSON.
    @return Dictionnaire de clés et traductions.
    """
    catalog = json.loads(data, object_pairs_hook=unique_object)
    if not isinstance(catalog, dict) or not catalog:
        raise ValueError('Le catalogue doit être un objet JSON non vide.')
    for key, value in catalog.items():
        if not KEY.fullmatch(key) or not isinstance(value, str) or not value.strip():
            raise ValueError(f'Clé ou traduction invalide : {key}')
        if any(ord(char) < 32 or 0xD800 <= ord(char) <= 0xDFFF for char in value):
            raise ValueError(f'Texte de contrôle ou Unicode invalide : {key}')
        parameters(value)
    return catalog


def verify(reference, translation):
    """Compare les clés et les paramètres des deux catalogues.
    @param reference Catalogue anglais de référence.
    @param translation Catalogue à contrôler.
    @return Aucun (void), lève ValueError en cas d'écart.
    """
    if reference.keys() != translation.keys():
        raise ValueError(f'Clés manquantes : {sorted(reference.keys() - translation.keys())} ; '
                         f'clés supplémentaires : {sorted(translation.keys() - reference.keys())}')
    for key, value in reference.items():
        if parameters(value) != parameters(translation[key]):
            raise ValueError(f'Paramètres différents : {key}')
        if key.endswith('.one') and key[:-4] + '.other' not in reference:
            raise ValueError(f'Forme plurielle manquante : {key}')
        if key.endswith('.other') and key[:-6] + '.one' not in reference:
            raise ValueError(f'Forme singulière manquante : {key}')


def pseudo(text):
    """Allonge et accentue les parties littérales sans modifier les paramètres.
    @param text Traduction originale.
    @return Texte de pseudo-localisation.
    """
    parts = re.split(r'(\{[A-Za-z_][A-Za-z0-9_]*\})', text)
    for index in range(0, len(parts), 2):
        parts[index] = parts[index].translate(ACCENTS)
    extra = '·' * max(1, len(PARAMETER.sub('', text)) // 3)
    return '[!! ' + ''.join(parts) + ' ' + extra + ' !!]'


def write_header(path, catalogs):
    """Émet un en-tête C++ déterministe avec les catalogues intégrés.
    @param path Fichier généré dans le répertoire de build.
    @param catalogs Couples nom du tableau et catalogue validé.
    @return Aucun (void).
    """
    lines = ['/**', ' * @file catalog_data.hpp',
             ' * @brief Catalogues intégrés générés depuis les JSON vérifiés.', ' */',
             '#pragma once', '#include "i18n/catalog.hpp"', '#include <array>',
             '/** @brief Données générées des catalogues. */',
             'namespace tinytracks::i18n {']
    for name, catalog in catalogs:
        lines.append('/** @brief Catalogue intégré de la locale correspondante. */')
        lines.append(f'inline constexpr std::array<TranslationEntry, {len(catalog)}> {name}{{{{')
        for key, value in sorted(catalog.items()):
            lines.append('    {' + json.dumps(key) + ', ' + json.dumps(value, ensure_ascii=False) + '},')
        lines.append('}};')
    lines.append('} // namespace tinytracks::i18n')
    path.parent.mkdir(parents=True, exist_ok=True)
    content = '\n'.join(lines) + '\n'
    if not path.exists() or path.read_text(encoding='utf-8') != content:
        path.write_text(content, encoding='utf-8')


def self_test():
    """Exécute les cas positifs et négatifs du contrôleur.
    @param none Aucun paramètre.
    @return Aucun (void), lève AssertionError si un contrôle échoue.
    """
    reference = parse_catalog('{"ui.test": "{name}"}')
    verify(reference, parse_catalog('{"ui.test": "Bonjour {name}"}'))
    for invalid in ('{"ui.test":"a","ui.test":"b"}', '{"ui.test":42}',
                    '{"ui.test":"{broken"}', '{"UI.Test":"x"}', '{invalid'):
        try:
            parse_catalog(invalid)
        except ValueError:
            continue
        raise AssertionError(f'Catalogue invalide accepté : {invalid}')
    for invalid in ({'ui.other': '{name}'}, {'ui.test': '{wrong}'}):
        try:
            verify(reference, invalid)
        except ValueError:
            continue
        raise AssertionError('Écart de catalogue accepté.')
    if parameters(pseudo('Hello {name}')) != {'name'}:
        raise AssertionError('La pseudo-locale a modifié un paramètre.')
    print('Contrôleur i18n : tests positifs et négatifs réussis.')


def main():
    """Vérifie les ressources et écrit les sorties demandées.
    @param none Aucun paramètre.
    @return Zéro en cas de succès, un en cas d'échec.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1] / 'assets/i18n')
    parser.add_argument('--header', type=Path)
    parser.add_argument('--pseudo-output', type=Path)
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    try:
        if args.self_test:
            self_test()
        english = parse_catalog((args.root / 'en.json').read_text(encoding='utf-8'))
        french = parse_catalog((args.root / 'fr.json').read_text(encoding='utf-8'))
        verify(english, french)
        pseudolocale = {key: pseudo(value) for key, value in english.items()}
        verify(english, pseudolocale)
        if args.header:
            write_header(args.header, [('kEnglish', english), ('kFrench', french), ('kPseudo', pseudolocale)])
        if args.pseudo_output:
            args.pseudo_output.parent.mkdir(parents=True, exist_ok=True)
            args.pseudo_output.write_text(json.dumps(pseudolocale, ensure_ascii=False, indent=4) + '\n', encoding='utf-8')
        print(f'Catalogues : {len(english)} clés, FR/EN/pseudo conformes.')
    except (OSError, ValueError, AssertionError) as error:
        print(f'Erreur i18n : {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
