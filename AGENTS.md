# AGENTS.md — Règles impératives de TinyTracks

Ces instructions s'appliquent à tout le dépôt, y compris aux contributions humaines et aux agents de développement. Ce fichier est l'unique référentiel des conventions de développement. Lire également PLAN_DE_REALISATION.md avant toute modification. Les règles ne peuvent pas être contournées pour faire passer un test.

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

## 6. Conventions de nommage et organisation

| Élément | Convention | Exemple |
|---|---|---|
| Fichier C++ | snake_case, .hpp / .cpp | track_piece.hpp |
| Type (classe, structure, enum) | PascalCase | TrackPiece |
| Fonction ou méthode | camelCase, verbe explicite | connectPorts |
| Variable locale, paramètre | camelCase | targetSpeed |
| Membre privé ou protégé | camelCase suivi de _ | speed_ |
| Constante nommée constexpr | kPascalCase | kMaxSpeed |
| Valeur enum class | PascalCase | TrackType::Straight |
| Namespace | minuscules, snake_case si nécessaire | tinytracks::railway |
| Identifiant de ressource | ASCII stable, snake_case, hiérarchie par points | rail.curve_left |
| Clé de traduction | ASCII stable, hiérarchie par points | ui.train.speed |

Inclure les dépendances directes, commencer les .cpp par leur en-tête associé lorsqu'il existe, préférer pragma once. Les dépendances tierces sont épinglées à une version ou un commit et accompagnées de leur licence. Aucun code tiers copié sans provenance. Les règles plus fines de formatage et leur outillage seront mis en œuvre en P1.03, sans désactiver le contrôle documentaire existant.

Utiliser RAII, std::unique_ptr pour la propriété exclusive lorsque l'allocation est nécessaire, références pour les dépendances non nulles, pointeurs non propriétaires explicitement documentés. Les handles GPU et les services plateforme restent aux frontières du métier. Utiliser des erreurs typées pour les échecs attendus, notamment données invalides, placement refusé et stockage indisponible ; ne pas utiliser les exceptions comme contrôle de flux normal. Le choix du type de résultat sera validé lors du socle et de la matrice C++.

## 7. Données et géométrie

- JSON UTF-8 sans BOM ; noms de propriétés en snake_case ; clés stables et sensibles à la casse. Ne pas dépendre de l'ordre des propriétés. Indentation de quatre espaces pour les fichiers versionnés lisibles.
- Coordonnées du monde : X/Z au sol et Y vers le haut. Unité logique commune ; dimensions de la grille, des rails et des ports à fixer en P2.02. Documenter les unités dans le code et les schémas.
- Identifiants de types et d'instances distincts, sérialisables et indépendants de la langue et des handles graphiques ; ne pas utiliser l'index d'un vecteur comme identifiant persistant. Les identifiants des types restent stables. Si des IDs numériques 64 bits sont retenus, les encoder en chaînes décimales dans les fichiers interchangeables pour éviter toute perte de précision JavaScript.
- Encodage et signification des orientations explicites ; utiliser des radians dans les calculs internes et documenter les unités de chaque champ sérialisé. Valider les connexions par positions, directions et altitudes logiques quantifiées.
- Sauvegardes : format_version entier, DTO indépendants du moteur, reconstruction du graphe au chargement, validation transactionnelle. Pendant le développement, ne pas incrémenter automatiquement la version à chaque modification ; une fois un format public établi, toute incompatibilité exige une version ou une migration documentée. Ne jamais prétendre qu'un ancien format est compatible sans test.
- Refuser les valeurs numériques non finies, les tailles excessives, les références manquantes et identifiants dupliqués. Ne pas charger de script exécutable depuis une sauvegarde.
- Les paramètres utilisateur sont séparés des données de monde. Les textes visibles proviennent de catalogues en/fr et clés stables ; les noms saisis par les joueurs ne sont pas traduits.
- Le déterminisme de la simulation est testé avec pas de temps fixe et ordre de traitement explicite ; ne pas promettre un déterminisme binaire identique sur des architectures différentes sans mesure.

## 8. Ressources et modèles originaux

Sources de production et scripts dans art/, exports GLB dans assets/models/, catalogues et paramètres versionnés. Génération reproductible à partir de paramètres explicites, sans hasard non initialisé. Les modèles de rails et leurs données de connexion doivent partager la même définition géométrique.

Documenter chaque ressource : identifiant, origine, outil/script, paramètres de génération, licence applicable et éventuelle attribution. Les éléments externes exigent une licence vérifiée avant intégration. Les sources Blender ne sont pas une dépendance d'exécution. Les budgets de polygones, pivots, dimensions et règles d'export seront fixés et testés dans les tâches dédiées. Ne pas intégrer une image de référence comme si elle était un modèle original.

## 9. Git et commits

- Une tâche du backlog à la fois, sans développement anticipé de la suivante.
- Commits courts et cohérents, au format type: description explicite en français. Préfixes : feat, fix, refactor, test, docs, build, chore, perf, style. Exemple : docs: valider les conventions P0.02.
- Ajouter l'identifiant de tâche dans la description ou le corps du commit lorsqu'il est utile. Ne pas mêler modifications fonctionnelles et nettoyage sans rapport.
- Travailler sur main pour les changements documentaires isolés, conformément à l'usage actuel du dépôt. Pour une évolution expérimentale ou risquée, préférer une branche dédiée et une intégration contrôlée.
- Pas de force-push, réécriture d'historique ou suppression de fichiers utilisateur sans accord. Pas de secrets, SDK locaux, caches, artefacts de compilation, signatures privées ni dépendances téléchargées dans Git.
- Backlog et décisions conservés en Markdown. Cocher uniquement après recette du livrable et vérification de la mise à jour distante.

## 10. Recette et traçabilité complémentaires

Pas de workflow GitHub Actions. Le contrôle automatique documenté dans AGENTS.md est obligatoire à chaque build ; relier toute nouvelle cible applicative à check_coding_rules. Tests métier via CTest ; exécution locale des quatre chaînes de compilation au jalon. Les contrôles C++ ne remplacent pas la revue humaine des autres langages, des modèles et du sens des commentaires.

Pour chaque tâche, consigner le périmètre, les commandes réellement exécutées, les résultats et les limitations. Une tâche exclusivement documentaire est recettée par lecture, vérification des liens et comparaison avec le plan ; aucun résultat de build ne peut en être déduit. Si un contrôle obligatoire ne peut pas être exécuté faute de dépendance, le signaler explicitement et ne pas assimiler cette absence à une réussite.

## 11. Licence

Voir [LICENSE](LICENSE), unique référence pour le texte officiel et son périmètre. Le code et les scripts logiciels originaux sont source-available sous PolyForm Noncommercial 1.0.0 ; aucune licence commerciale générale n'est accordée. Les assets et la documentation originaux restent hors de cette concession sauf désignation explicite. Respecter les licences propres aux composants tiers. Aucun changement de régime sans accord explicite du propriétaire. Clarifier les droits sur les contributions tierces avant leur acceptation et toute commercialisation. Le dépôt public et la licence non commerciale ne constituent pas une protection technique contre la copie.
