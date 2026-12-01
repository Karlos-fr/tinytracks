#!/usr/bin/env python3
"""@file check_coding_rules.py
@brief Vérifie la documentation structurelle des sources C/C++ de TinyTracks.
"""

import argparse
import bisect
import re
import sys
from pathlib import Path

from tree_sitter import Language, Parser
import tree_sitter_cpp


# Extensions et répertoires relevant du contrôle local.
SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".ixx", ".cppm"}
EXCLUDED = {".git", ".venv", "venv", "vendor", "third_party", "third-party", "external", "_deps", "generated", "CMakeFiles", "node_modules"}
DECLARATIONS = {"declaration", "field_declaration", "function_definition", "type_definition", "alias_declaration", "concept_definition"}
TYPES = {"class_specifier", "struct_specifier", "union_specifier", "enum_specifier"}
WRAPPERS = {"template_declaration", "friend_declaration", "export_declaration"}
PARAMETERS = {"parameter_declaration", "optional_parameter_declaration", "variadic_parameter_declaration"}
NAMES = {"identifier", "field_identifier", "type_identifier", "operator_name", "destructor_name", "qualified_identifier", "template_function"}


def walk(node):
    """Parcourt l'arbre syntaxique.
    @param node Racine du sous-arbre.
    @return Itérateur sur les nœuds nommés.
    """
    yield node
    for child in node.named_children:
        yield from walk(child)


def raw(node, data):
    """Extrait le texte UTF-8 d'un nœud.
    @param node Nœud syntaxique.
    @param data Octets du fichier.
    @return Texte du nœud.
    """
    return data[node.start_byte:node.end_byte].decode("utf-8")


def owner(node):
    """Remonte les enveloppes d'une déclaration.
    @param node Entité à documenter.
    @return Nœud dont le début doit suivre le commentaire.
    """
    while node.parent and node.parent.type in WRAPPERS:
        node = node.parent
    return node


def local(node):
    """Détermine si une déclaration est locale à une fonction.
    @param node Déclaration examinée.
    @return Vrai dans un bloc ou une lambda.
    """
    parent = node.parent
    while parent:
        if parent.type in {"compound_statement", "lambda_expression"}:
            return True
        if parent.type in TYPES:
            return False
        parent = parent.parent
    return False


def declarator_child(node):
    """Retrouve le déclarateur imbriqué, y compris les parenthèses.
    @param node Déclarateur courant.
    @return Déclarateur enfant ou None.
    """
    child = node.child_by_field_name("declarator")
    if child is None and node.type in {"parenthesized_declarator", "reference_declarator", "attributed_declarator", "variadic_declarator"}:
        child = next((c for c in node.named_children if c.type in NAMES or "declarator" in c.type), None)
    return child


def chain(node):
    """Déroule le déclarateur jusqu'au nom.
    @param node Déclarateur initial.
    @return Liste des nœuds imbriqués.
    """
    result = []
    while node is not None:
        result.append(node)
        node = declarator_child(node)
    return result


def function_declarator(node):
    """Distingue une fonction d'une variable pointeur de fonction.
    @param node Déclarateur externe.
    @return Déclarateur de fonction ou None.
    """
    nodes = chain(node)
    meaningful = [n for n in nodes if n.type in {"function_declarator", "pointer_declarator", "reference_declarator", "array_declarator"}]
    if meaningful and meaningful[-1].type == "function_declarator":
        return meaningful[-1]
    return None


def parameter_names(fn, data):
    """Lit les noms des paramètres depuis l'arbre syntaxique.
    @param fn Déclarateur de fonction.
    @param data Octets source.
    @return Noms et nombre de paramètres non nommés.
    """
    names = []
    unnamed = 0
    params = fn.child_by_field_name("parameters")
    if params is None:
        return names, unnamed
    for param in params.children:
        if param.type == "...":
            names.append("...")
        elif param.type in PARAMETERS:
            if raw(param, data).strip() == "void":
                continue
            decl = param.child_by_field_name("declarator")
            path = chain(decl)
            if path and path[-1].type in NAMES:
                names.append(raw(path[-1], data))
            else:
                unnamed += 1
    return names, unnamed


def fields(comment, tag):
    """Extrait les balises documentaires sur leurs lignes.
    @param comment Texte du bloc documentaire.
    @param tag Nom de la balise recherchée.
    @return Liste des valeurs, éventuellement vides.
    """
    if not comment:
        return []
    body = comment[3:-2]
    return re.findall(r"(?m)^[ \t]*\*?[ \t]*@" + re.escape(tag) + r"\b[ \t]*([^\r\n]*)", body)


def entities(root):
    """Sélectionne les entités documentables et leurs déclarateurs.
    @param root Racine syntaxique.
    @return Couples (entité, déclarateurs de fonction).
    """
    for node in walk(root):
        if node.type in DECLARATIONS:
            if local(node) and node.type != "function_definition":
                continue
            decls = node.children_by_field_name("declarator")
            # Les spécificateurs de type et leur déclaration englobante
            # partagent un commentaire ; ne pas signaler deux fois le type.
            type_node = node.child_by_field_name("type")
            if not decls and type_node is not None and type_node.type in TYPES:
                continue
            yield node, decls
        elif node.type in TYPES and node.child_by_field_name("body") is not None:
            parent = node.parent
            if parent and parent.type in DECLARATIONS:
                yield parent, []
            else:
                yield node, []
        elif node.type in {"namespace_definition", "enumerator", "preproc_def", "preproc_function_def"}:
            if node.type == "namespace_definition" and node.child_by_field_name("name") is None:
                continue
            # Garde d'inclusion classique : #ifndef X / #define X.
            if node.type == "preproc_def" and node.parent and node.parent.type == "preproc_ifdef":
                name = node.child_by_field_name("name")
                guard = node.parent.child_by_field_name("name")
                if name is not None and guard is not None and name.text == guard.text and node.child_by_field_name("value") is None:
                    continue
            yield node, []


def check_text(path, data):
    """Contrôle un fichier sans dépendre de sa compilation.
    @param path Chemin affiché dans les diagnostics.
    @param data Contenu UTF-8 sous forme d'octets.
    @return Liste des diagnostics.
    """
    errors = []
    data = data.removeprefix(b"\xef\xbb\xbf")

    def report(line, rule, message):
        """Ajoute un diagnostic.
        @param line Numéro de ligne.
        @param rule Identifiant de règle.
        @param message Motif de l'échec.
        @return Aucun (void).
        """
        errors.append(f"{path}:{line}: {rule}: {message}")

    try:
        data.decode("utf-8")
    except UnicodeDecodeError:
        report(1, "DOC000", "Le fichier doit être encodé en UTF-8.")
        return errors
    root = Parser(Language(tree_sitter_cpp.language())).parse(data).root_node
    if root.has_error:
        for node in walk(root):
            if node.is_error or node.is_missing:
                report(node.start_point.row + 1, "DOC001", "Syntaxe C++ non analysable ; vérifier le code ou la grammaire.")
        if not errors:
            report(1, "DOC001", "Syntaxe C++ non analysable.")
    comments = sorted((n for n in walk(root) if n.type == "comment"), key=lambda n: n.end_byte)
    ends = [n.end_byte for n in comments]
    header = next((n for n in comments if not data[:n.start_byte].strip()), None)
    header_text = raw(header, data) if header is not None else ""
    if not header_text.startswith("/**") or fields(header_text, "file") != [Path(path).name] or not any(v.strip() for v in fields(header_text, "brief")):
        report(1, "DOC010", "En-tête initial obligatoire : /**, @file nom exact et @brief non vide.")

    seen = set()
    for node, decls in entities(root):
        anchor = owner(node)
        key = (anchor.start_byte, anchor.end_byte)
        if key in seen:
            continue
        seen.add(key)
        line = anchor.start_point.row + 1
        idx = bisect.bisect_right(ends, anchor.start_byte) - 1
        comment = ""
        if idx >= 0:
            previous = comments[idx]
            if previous != header and not data[previous.end_byte:anchor.start_byte].strip():
                comment = raw(previous, data)
        if not comment.startswith("/**") or not any(v.strip() for v in fields(comment, "brief")):
            report(line, "DOC020", "Entité sans bloc documentaire /** @brief immédiatement précédent.")
            continue
        if len(decls) > 1:
            report(line, "DOC021", "Une seule entité par déclaration.")
        for decl in decls:
            fn = function_declarator(decl)
            if fn is None:
                continue
            names, unnamed = parameter_names(fn, data)
            if unnamed:
                report(line, "DOC030", "Tous les paramètres doivent être nommés.")
            expected = names if names else ["none"]
            documented = []
            for value in fields(comment, "param"):
                parts = value.strip().split(None, 1)
                if len(parts) != 2 or not parts[1].strip():
                    report(line, "DOC031", "@param doit contenir le nom et une description.")
                else:
                    documented.append(parts[0])
            if sorted(documented) != sorted(expected):
                report(line, "DOC032", f"@param attendus {expected}, trouvés {documented}.")
            returns = fields(comment, "return")
            if len(returns) != 1 or not returns[0].strip():
                report(line, "DOC033", "@return obligatoire et non vide, même sans valeur de retour.")
    return errors


def sources(root):
    """Liste les sources propres au projet sans dépendances générées.
    @param root Racine du dépôt.
    @return Itérateur sur les chemins des sources.
    """
    for path in sorted(root.rglob("*")):
        relative = path.relative_to(root)
        if any(part in EXCLUDED or part.startswith(("build", "cmake-build", ".")) for part in relative.parts[:-1]):
            continue
        if path.is_file() and not path.is_symlink() and path.suffix.lower() in SUFFIXES:
            yield path


def main():
    """Lance le contrôle et produit un code de sortie.
    @param none Aucun paramètre.
    @return 0 si conforme, 1 sinon.
    """
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    args = cli.parse_args()
    root = args.root.resolve()
    if not root.is_dir():
        print(f"Racine invalide : {root}", file=sys.stderr)
        return 1
    count = 0
    errors = []
    for path in sources(root):
        count += 1
        errors.extend(check_text(str(path.relative_to(root)), path.read_bytes()))
    for error in errors:
        print(error, file=sys.stderr)
    print(f"Contrôle documentaire : {count} fichier(s), {len(errors)} violation(s).")
    if not count:
        print("ATTENTION : aucune source C/C++ ; contrôle du jeu encore non applicable.")
    return int(bool(errors))


if __name__ == "__main__":
    sys.exit(main())
