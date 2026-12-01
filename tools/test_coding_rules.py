#!/usr/bin/env python3
"""@file test_coding_rules.py
@brief Tests positifs et négatifs du contrôleur documentaire.
"""

import tempfile
import unittest
from pathlib import Path

from check_coding_rules import check_text, sources


HEADER = "/**\n * @file sample.cpp\n * @brief Exemple de recette.\n */\n"
DOC = "/**\n * @brief Calcule le résultat.\n * @param x Valeur initiale.\n * @return Valeur calculée.\n */\n"
ZERO = "/**\n * @brief Initialise la valeur.\n * @param none Aucun paramètre.\n * @return Aucun (void).\n */\n"
BRIEF = "/**\n * @brief Entité de recette.\n */\n"


def violations(code):
    """Analyse un exemple de fichier source.
    @param code Texte du fichier.
    @return Diagnostics du contrôleur.
    """
    return check_text("sample.cpp", code.encode("utf-8"))


class CodingRulesTests(unittest.TestCase):
    """Vérifie les règles et les régressions du contrôleur."""

    def test_valid_function(self):
        """Accepte une fonction documentée."""
        self.assertEqual(violations(HEADER + DOC + "int f(int x) { return x; }\n"), [])

    def test_valid_zero(self):
        """Accepte une fonction sans paramètre avec retour void."""
        self.assertEqual(violations(HEADER + ZERO + "void f() {}\n"), [])

    def test_missing_header(self):
        """Refuse une source sans en-tête."""
        self.assertTrue(any("DOC010" in e for e in violations(DOC + "int f(int x);")))

    def test_missing_entity(self):
        """Refuse une déclaration ou une définition non documentée."""
        for code in ("int f(int x);", "int f(int x) { return x; }", "struct S {};", "enum class E { A };"):
            with self.subTest(code=code):
                self.assertTrue(any("DOC020" in e for e in violations(HEADER + code)))

    def test_parameter(self):
        """Refuse un nom erroné, un doublon ou un paramètre absent."""
        for doc in (DOC.replace("@param x", "@param y"), DOC.replace(" * @param x Valeur initiale.\n", ""), DOC.replace("@param x Valeur initiale.", "@param x Valeur initiale.\n * @param x Doublon.")):
            with self.subTest(doc=doc):
                self.assertTrue(any("DOC032" in e for e in violations(HEADER + doc + "int f(int x);")))

    def test_empty_return(self):
        """Refuse un retour vide ou absent."""
        for doc in (DOC.replace("@return Valeur calculée.", "@return"), DOC.replace(" * @return Valeur calculée.\n", "")):
            self.assertTrue(any("DOC033" in e for e in violations(HEADER + doc + "int f(int x);")))

    def test_class(self):
        """Vérifie constructeur, méthode, membre et définition hors ligne."""
        code = HEADER + BRIEF + "class T {\npublic:\n" + ZERO + "T() = default;\n" + DOC + "int f(int x);\nprivate:\n" + BRIEF + "int value{};\n};\n" + DOC + "int T::f(int x) { return x; }\n"
        self.assertEqual(violations(code), [])
        self.assertTrue(any("DOC020" in e for e in violations(code.replace(DOC + "int T::f", "int T::f"))))

    def test_template(self):
        """Accepte un commentaire placé avant le template."""
        self.assertEqual(violations(HEADER + DOC + "template<class T> T f(T x) { return x; }\n"), [])

    def test_local_and_pointer(self):
        """Ne confond pas une variable locale ou un pointeur avec une fonction."""
        self.assertEqual(violations(HEADER + BRIEF + "int (*callback)(int);\n" + DOC + "int f(int x) { int y=x; return y; }\n"), [])

    def test_exclusions(self):
        """Ne contrôle pas les dépendances ni les sorties de build."""
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for name in ("src", "build", "third_party"):
                (root / name).mkdir()
                (root / name / "sample.cpp").touch()
            self.assertEqual(list(sources(root)), [root / "src" / "sample.cpp"])


if __name__ == "__main__":
    unittest.main()
