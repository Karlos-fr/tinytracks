# AGENTS.md — Règles impératives de TinyTracks

Ces instructions s'appliquent à tout le dépôt, y compris aux contributions humaines et aux agents de développement. Lire également PLAN_DE_REALISATION.md avant toute modification. Les règles ne peuvent pas être contournées pour faire passer un test.

## 1. Architecture et langage

- C++23 commun aux quatre plateformes, C++26 dès validation des toolchains ; pas d'extension propriétaire non isolée.
- Windows, Linux, Android, WebAssembly : une seule logique applicative. Isoler les adaptations dans platform/ et les scripts de compilation.
- Séparer simulation, rendu, interface, stockage et services plateforme ; aucun appel Raylib dans le core métier.
- Utiliser RAII, ownership explicite, types forts lorsque pertinents, const-correctness, std::span et conteneurs standard. Éviter new/delete manuels, état global mutable et macros métier.
- Identifiants en anglais : types PascalCase, fonctions/variables camelCase, constantes constexpr kPascalCase, fichiers snake_case. Préférer des noms explicites.
- Indentation de quatre espaces, pas de tabulations, accolades pour les blocs de contrôle, includes explicites, UTF-8. Utiliser clang-format lorsque sa configuration sera ajoutée.
- Tous les textes affichés au joueur passent par le système de traduction. Les commentaires et documents techniques sont rédigés en français.

## 2. En-tête obligatoire de chaque fichier de code C/C++

Le premier élément non blanc du fichier est un bloc documentaire /** ... */ contenant @file avec le nom exact du fichier et @brief avec un résumé concret de son rôle. Il précède les includes, pragma once ou autres directives. Ne pas inventer d'auteur, de date ni ajouter de métadonnée répétitive. Exemple :

```cpp
/**
 * @file train.hpp
 * @brief Déclare les commandes et l'état logique d'une locomotive.
 */

#pragma once
```

Les autres fichiers de code (Python, GLSL, JavaScript, CMake, scripts, etc.) suivent le même principe, adapté à leur syntaxe de commentaire. Le contrôle automatisé initial couvre les fichiers C/C++ du projet ; les autres langages nécessitent une revue jusqu'à l'ajout de contrôleurs dédiés.

## 3. En-tête obligatoire de chaque entité C/C++

Un bloc /** ... */ avec @brief non vide précède immédiatement chaque entité : namespace nommé, classe, structure, union, énumération, valeur d'énumération, alias, concept, constante, variable de portée fichier ou membre, macro nommée hors garde d'inclusion, fonction, méthode (publique, protégée ou privée), constructeur, destructeur et opérateur. Les déclarations **et** les définitions hors ligne ont chacune leur bloc, même si elles concernent la même fonction. Un template est documenté avant le mot-clé template. Une entité par déclaration (pas de déclaration multiple). Les variables locales ordinaires et lambdas n'exigent pas ce bloc, mais documenter les invariants non évidents. Un commentaire de fichier ne remplace jamais celui d'une entité.

```cpp
/**
 * @brief Représente la vitesse et les commandes d'une locomotive.
 */
class Train {
public:
    /**
     * @brief Initialise une locomotive immobile.
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    Train() = default;

    /**
     * @brief Fixe la vitesse cible de la locomotive.
     * @param speed Vitesse cible exprimée en unités par seconde.
     * @return Aucun (void).
     */
    void setSpeed(float speed);

    /**
     * @brief Retourne la vitesse actuelle de la locomotive.
     * @param none Aucun paramètre.
     * @return Vitesse actuelle en unités par seconde.
     */
    [[nodiscard]] float speed() const;

private:
    /**
     * @brief Vitesse actuelle en unités par seconde.
     */
    float speed_{0.0F};
};
```

### Règles des fonctions

- @brief : rôle réel, pas une paraphrase inutile du nom.
- @param : une ligne par paramètre réel, avec son **nom exact** et une description non vide (unités, domaine et ownership si pertinents). Nommer tous les paramètres, même inutilisés. Variadiques C : utiliser @param ... et expliquer leur contrat.
- Si aucun paramètre : écrire exactement une ligne @param none Aucun paramètre. Le marqueur none est une convention interne, pas un vrai paramètre Doxygen.
- @return : obligatoire, même pour void, constructeur et destructeur. Indiquer Aucun (void)., Aucun (constructeur). ou Aucun (destructeur). lorsque pertinent.
- @tparam : documenter chaque paramètre de template avec son nom et son rôle.
- Ajouter @throws si exception significative, @pre/@post si contrat utile. Documenter les pointeurs nuls, effets de bord, invariants et valeurs limites lorsque nécessaire.
- Pas de bloc vide, TBD, TODO, description factice ni suppression de test destinée à masquer une non-conformité.
- Les commentaires doivent évoluer avec les signatures. Les commentaires internes expliquent le pourquoi et les choix délicats, pas chaque instruction triviale.

## 4. Contrôle local obligatoire — aucun GitHub Actions

Installer une fois Python 3.10+ sur la machine de développement et les dépendances épinglées :

```sh
python -m pip install -r tools/requirements-dev.txt
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Le build par défaut exécute automatiquement la cible check_coding_rules (auto-tests du contrôleur puis analyse des sources). CTest expose également les deux tests. La dépendance est obligatoire ; CMake refuse la configuration si elle manque. Ne pas désactiver le contrôle ; lors de l'ajout des cibles applicatives, leur ajouter explicitement add_dependencies(cible check_coding_rules) afin que les builds ciblés soient également protégés. Le Python est celui de la machine hôte, pas du sysroot Android/WASM.

Le contrôle peut aussi être lancé sans compiler :

```sh
python tools/check_coding_rules.py --root .
python tools/test_coding_rules.py
```

Les diagnostics donnent fichier, ligne, règle et motif ; une violation renvoie un code non nul. Les fichiers tiers, générés et les sorties de build sont exclus. Les tests de non-régression comportent des exemples valides et volontairement non conformes. Un scan vide est explicitement signalé (autorisé pendant l'amorçage du dépôt, ne constitue pas une preuve de conformité du futur jeu).

L'analyseur s'appuie sur Tree-sitter C++ et non une reconnaissance de signatures par expressions régulières ; les balises documentaires sont contrôlées textuellement. Ce n'est pas un compilateur ni une preuve de conformité exhaustive : les macros générant des déclarations, certaines syntaxes C++ récentes, branches préprocesseur complexes et la pertinence linguistique/sémantique des descriptions exigent une revue. Une erreur de parsing est bloquante et doit être investiguée. Les @tparam et les règles de style générales sont à vérifier en revue tant que les contrôles correspondants ne sont pas implémentés. Ne jamais prétendre qu'un test non exécuté a réussi.

## 5. Recette et gestion du travail

- Avant de commencer, identifier les tâches du plan et leurs critères de validation ; ne pas élargir le périmètre sans nécessité.
- Ajouter ou mettre à jour les tests métier pour chaque changement de comportement.
- Avant chaque commit : exécuter le contrôleur, ses auto-tests, les tests locaux applicables et le build disponible ; consigner les plateformes réellement testées et celles restant à vérifier.
- Ne pas créer de workflow GitHub Actions, ni consommer de minutes CI. La matrice des quatre plateformes est exécutée localement dès disponibilité de leurs SDK. Un build réussi sur une plateforme ne vaut pas validation des trois autres.
- Mettre à jour le backlog Markdown après recette réelle, jamais sur la seule base de code écrit.
- Ne pas modifier ces règles, diminuer leur portée, ajouter des exclusions ou ignorer un échec sans accord explicite du propriétaire du projet.
