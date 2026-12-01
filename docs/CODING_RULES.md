# Conventions complémentaires de développement — TinyTracks

> Référentiel complémentaire établi pour P0.02.
> Les instructions normatives de [AGENTS.md](../AGENTS.md) prévalent, notamment les en-têtes documentaires et le contrôle local obligatoire. Le [plan de réalisation](../PLAN_DE_REALISATION.md) fixe le périmètre et les critères de recette. En cas d'incohérence, signaler le conflit au propriétaire avant de modifier une règle.

## 1. Code et organisation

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

Utiliser les en-têtes en français avec @file, @brief, @param et @return suivant AGENTS.md ; ne pas substituer un autre format. Les déclarations et définitions sont documentées séparément. Éviter les commentaires trompeurs ou redondants. Les noms de code et clés de données restent en anglais, indépendants de la langue de l'interface.

Inclure les dépendances directes, commencer les .cpp par leur en-tête associé lorsqu'il existe, préférer pragma once. Les dépendances tierces sont épinglées à une version ou un commit et accompagnées de leur licence. Aucun code tiers copié sans provenance. Les règles plus fines de formatage et leur outillage seront mis en œuvre en P1.03, sans désactiver le contrôle documentaire existant.

Utiliser RAII, std::unique_ptr pour la propriété exclusive lorsque l'allocation est nécessaire, références pour les dépendances non nulles, pointeurs non propriétaires explicitement documentés. Les handles GPU et les services plateforme restent aux frontières du métier. Utiliser des erreurs typées pour les échecs attendus, notamment données invalides, placement refusé et stockage indisponible ; ne pas utiliser les exceptions comme contrôle de flux normal. Le choix du type de résultat sera validé lors du socle et de la matrice C++.

## 2. Données et géométrie

- JSON UTF-8 sans BOM ; noms de propriétés en snake_case ; clés stables et sensibles à la casse. Ne pas dépendre de l'ordre des propriétés. Indentation de quatre espaces pour les fichiers versionnés lisibles.
- Coordonnées du monde : X/Z au sol et Y vers le haut. Unité logique commune ; dimensions de la grille, des rails et des ports à fixer en P2.02. Documenter les unités dans le code et les schémas.
- Identifiants de types et d'instances distincts, sérialisables et indépendants de la langue et des handles graphiques ; ne pas utiliser l'index d'un vecteur comme identifiant persistant. Les identifiants des types restent stables. Si des IDs numériques 64 bits sont retenus, les encoder en chaînes décimales dans les fichiers interchangeables pour éviter toute perte de précision JavaScript.
- Encodage et signification des orientations explicites ; utiliser des radians dans les calculs internes et documenter les unités de chaque champ sérialisé. Valider les connexions par positions, directions et altitudes logiques quantifiées.
- Sauvegardes : format_version entier, DTO indépendants du moteur, reconstruction du graphe au chargement, validation transactionnelle. Pendant le développement, ne pas incrémenter automatiquement la version à chaque modification ; une fois un format public établi, toute incompatibilité exige une version ou une migration documentée. Ne jamais prétendre qu'un ancien format est compatible sans test.
- Refuser les valeurs numériques non finies, les tailles excessives, les références manquantes et identifiants dupliqués. Ne pas charger de script exécutable depuis une sauvegarde.
- Les paramètres utilisateur sont séparés des données de monde. Les textes visibles proviennent de catalogues en/fr et clés stables ; les noms saisis par les joueurs ne sont pas traduits.
- Le déterminisme de la simulation est testé avec pas de temps fixe et ordre de traitement explicite ; ne pas promettre un déterminisme binaire identique sur des architectures différentes sans mesure.

## 3. Ressources et modèles originaux

Sources de production et scripts dans art/, exports GLB dans assets/models/, catalogues et paramètres versionnés. Génération reproductible à partir de paramètres explicites, sans hasard non initialisé. Les modèles de rails et leurs données de connexion doivent partager la même définition géométrique.

Documenter chaque ressource : identifiant, origine, outil/script, paramètres de génération, licence applicable et éventuelle attribution. Les éléments externes exigent une licence vérifiée avant intégration. Les sources Blender ne sont pas une dépendance d'exécution. Les budgets de polygones, pivots, dimensions et règles d'export seront fixés et testés dans les tâches dédiées. Ne pas intégrer une image de référence comme si elle était un modèle original.

## 4. Git et commits

- Une tâche du backlog à la fois, sans développement anticipé de la suivante.
- Commits courts et cohérents, au format type: description explicite en français. Préfixes : feat, fix, refactor, test, docs, build, chore, perf, style. Exemple : docs: valider les conventions P0.02.
- Ajouter l'identifiant de tâche dans la description ou le corps du commit lorsqu'il est utile. Ne pas mêler modifications fonctionnelles et nettoyage sans rapport.
- Travailler sur main pour les changements documentaires isolés, conformément à l'usage actuel du dépôt. Pour une évolution expérimentale ou risquée, préférer une branche dédiée et une intégration contrôlée.
- Pas de force-push, réécriture d'historique ou suppression de fichiers utilisateur sans accord. Pas de secrets, SDK locaux, caches, artefacts de compilation, signatures privées ni dépendances téléchargées dans Git.
- Backlog et décisions conservés en Markdown. Cocher uniquement après recette du livrable et vérification de la mise à jour distante.

## 5. Contrôles locaux

Pas de workflow GitHub Actions. Le contrôle automatique documenté dans AGENTS.md est obligatoire à chaque build ; relier toute nouvelle cible applicative à check_coding_rules. Tests métier via CTest ; exécution locale des quatre chaînes de compilation au jalon. Les contrôles C++ ne remplacent pas la revue humaine des autres langages, des modèles et du sens des commentaires.

Pour chaque tâche, consigner le périmètre, les commandes réellement exécutées, les résultats et les limitations. Une tâche exclusivement documentaire est recettée par lecture, vérification des liens et comparaison avec le plan ; aucun résultat de build ne peut en être déduit. Si un contrôle obligatoire ne peut pas être exécuté faute de dépendance, le signaler explicitement et ne pas assimiler cette absence à une réussite.

## 6. Licence

Voir [ADR-0001](decisions/0001-licence.md), [LICENSE](../LICENSE) et [LICENSE_SCOPE.md](../LICENSE_SCOPE.md). Le code et les scripts logiciels originaux sont source-available sous PolyForm Noncommercial 1.0.0 ; aucune licence commerciale générale n'est accordée. Les assets et la documentation originaux restent hors de cette concession sauf désignation explicite. Respecter les licences propres aux composants tiers. Aucun changement de régime sans accord explicite du propriétaire.
