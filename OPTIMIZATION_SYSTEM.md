# Système d’optimisation de Vitte — état vérifié

**État au 18 décembre 2026.** Ce rapport décrit le compilateur présent dans ce
dépôt et les mesures réalisées pendant cette étape. Il distingue les
transformations de Vitte de celles du backend QBE. Aucune passe ou option
d’optimisation n’est déclarée disponible si le code ne l’implémente pas.

## Résumé

Le frontend natif est écrit en C et génère du QBE IL. Le pilote appelle ensuite
QBE, puis le compilateur C hôte pour assembler le code et lier le runtime.
L’évaluateur de `src/eval.c` calcule déjà certaines expressions constantes
utilisées par le contrôle sémantique; il ne constitue pas un optimiseur de
l’AST ou de l’IR.

Ce dépôt ne contient pas de gestionnaire de passes Vitte, de vérificateur
d’IR dédié, de niveaux `-O`, de profils debug/release liés aux optimisations,
ni de cache de compilation. QBE effectue ses propres optimisations sans
contrôle de niveau fourni par le pilote Vitte. Pour cette raison, `-O0` ne
peut pas être présenté comme un mode sans optimisation et aucune comparaison
entre niveaux n’est disponible.

Le travail livré ici ajoute une mesure reproductible des phases du compilateur
et le point d’entrée `vitte bench compiler`. Aucune transformation du
compilateur n’a été modifiée; il n’existe donc pas de résultat « après
optimisation » à comparer à la référence.

## Architecture constatée

| Étape | Implémentation constatée | État |
|---|---|---|
| Lexer, parser et AST | Frontend C sous `src/` et structures `include/` | Présents |
| Vérification des types et analyse sémantique | `src/check.c`, `src/types.c`, magasins de types et portées | Présentes |
| Évaluation de constantes | `src/eval.c`, appelée par le contrôle sémantique pour des constantes et contraintes connues | Présente, limitée à l’évaluation de constantes |
| Génération QBE IL | `src/gen.c`, sérialisation par `src/emit.c` | Présente |
| Gestionnaire de passes Vitte | Aucun module `optimizer/`, aucune API de passe ou invalidation d’analyse | Absent |
| Vérificateur d’IR Vitte | Pas de vérification intermédiaire entre génération QBE IL et QBE | Absent |
| Backend | Binaire QBE externe sélectionné par le pilote; `QBEFLAGS` est vide dans `config.mk` | Présent, options d’optimisation non exposées |
| Runtime et bibliothèque standard | Runtime C sous `rt/`; modules Vitte sous `package/` | Présents, aucune passe d’optimisation propre |
| Profils | `VITTE_PROFILE` est signalé comme non implémenté par le CLI | Absents |
| Cache et compilation incrémentale | `VITTE_CACHE_DIR` est signalé comme inactif; pas de cache d’objets de traduction dans le pilote | Absents |
| Compilation parallèle | Aucun ordonnanceur de tâches de compilation dans le pilote | Absente |

L’audit n’a trouvé ni `COMPILER_AUDIT.md`, ni module d’optimisation existant.
`TYPE_SYSTEM.md` est présent. La génération QBE et l’édition de liens sont
orchestrées par `scripts/vitte`; le benchmark indique explicitement les phases
qu’il ne sépare pas.

## Responsabilités de QBE

Le QBE installé sur la machine mesurée est la version 1.3, fournie par
Homebrew. Sa CLI expose les cibles et les options d’entrée/sortie, sans
sélecteur de niveau d’optimisation. QBE réalise déjà des passes de backend,
notamment l’élimination de copies, la propagation conditionnelle parcimonieuse
de constantes et l’élimination d’instructions mortes. Les notes de la version
1.3 citent aussi GVN/GCM, des optimisations de boucles, l’élimination de
branches et la simplification du CFG. Ces transformations appartiennent à
QBE et leur présence exacte dépend de la version utilisée.

Références amont : [présentation et fonctionnalités de QBE](https://c9x.me/compile/),
[versions QBE](https://c9x.me/compile/releases.html), [notes de QBE 1.3](https://c9x.me/compile/release/qbe-1.3.html).

| Travail | Responsable constaté |
|---|---|
| Règles de types, résolution de noms, diagnostics et constantes exigées par la sémantique | Frontend Vitte |
| Simplification SSA, élimination des copies/instructions et génération assembleur | QBE, selon sa version |
| Assemblage, compilation du runtime et édition de liens | Compilateur C hôte appelé par le pilote |
| LTO ou optimisation globale après édition de liens | Non détectée et non revendiquée |

Le frontend émet le QBE IL sans pipeline d’optimisation Vitte configurable.
Ajouter un second constant folding ou un DCE sans mesurer les doublons avec
QBE risquerait de ralentir les compilations sans améliorer le code généré.

## Référence de performances

Les mesures sont enregistrées dans
[`benchmarks/compiler/baseline-2026-12-18-macos-arm64.json`](benchmarks/compiler/baseline-2026-12-18-macos-arm64.json).
Le protocole utilise un échauffement, puis onze répétitions, un cache de
fichiers chaud et un unique exécutable préalablement lancé pour mesurer le
temps d’exécution récurrent.

| Environnement | Valeur |
|---|---|
| Système / noyau | Darwin 25.6.0 |
| Machine | Apple M4, arm64, 16 Gio de mémoire |
| Vitte | `vittec 1.0_12.2026` |
| QBE | 1.3, cible `arm64_apple` |
| Source | `tests/vitte/native.vit`, 54 lignes, 1 182 octets |
| Échantillons | 11 mesures par phase après une chauffe |

| Phase | Médiane | p90 | Minimum | Maximum |
|---|---:|---:|---:|---:|
| Vérification frontend | 4,609 ms | 5,715 ms | 4,430 ms | 9,346 ms |
| Frontend et émission QBE IL | 4,704 ms | 5,012 ms | 4,607 ms | 8,003 ms |
| QBE IL vers assembleur | 4,973 ms | 5,150 ms | 4,814 ms | 7,127 ms |
| Compilateur C, assembleur et édition de liens du runtime | 189,691 ms | 193,733 ms | 183,441 ms | 230,617 ms |
| Compilation native complète via le pilote | 284,709 ms | 287,716 ms | 280,577 ms | 291,964 ms |
| Exécution du binaire chaud | 3,858 ms | 6,073 ms | 3,498 ms | 8,113 ms |

Tailles mesurées pour cet unique build dynamique hôte : QBE IL 9 845 octets,
assembleur 8 906 octets, exécutable 97 384 octets. L’exécutable affiche
`native-ok` et retourne 0.

Le plus gros poste mesuré séparément est le passage du compilateur C, de
l’assembleur et de l’éditeur de liens. Ces opérations sont regroupées par le
pilote en un appel au compilateur C : leur coût individuel n’est pas connu.
Le temps complet inclut aussi le démarrage du pilote, le frontend, QBE et
l’orchestration. Cette source courte ne suffit pas à caractériser les grands
projets, le temps froid, les performances du runtime, ni la consommation
mémoire.

La première tentative de protocole chronométrait le lancement unique de
plusieurs binaires fraîchement générés; macOS ajoutait alors la validation du
premier lancement. Ce biais a été retiré du benchmark final : chaque échantillon
d’exécution utilise le même binaire après échauffement.

## Commande de benchmark

`vitte bench compiler` mesure la vérification, l’émission QBE IL, QBE,
l’assemblage/compilation/édition de liens et l’exécution. Exemple :

```sh
vitte bench compiler --iterations 21 --json /tmp/vitte-benchmark.json
```

Le script `benchmarks/compiler/measure.py` rapporte les échantillons bruts,
médiane, p90, minimum, maximum, dispersion, versions détectables, cible QBE,
matériel et tailles d’artefacts. Le test CLI lance réellement ce benchmark et
valide la structure JSON. `make check` exécute ce test dans la suite `cli`.

Ce benchmark est une base de smoke/performance, pas encore la suite algorithmique
et applicative demandée. Il ne mesure pas la mémoire maximale, ne sépare pas
l’assembleur du compilateur C et du linker, et ne compare pas C, C++, Rust, Zig
ou Go. Les données ne sont pas publiées sur le site et aucune régression de
performance n’est bloquante en CI.

## Niveaux, profils et passes

| Fonction demandée | Résultat actuel |
|---|---|
| `-O0`, `-O1`, `-O2`, `-O3`, `-Os`, `-Oz` | Non implémentés; le pilote les rejette comme options inconnues |
| `--debug`, `--release` et priorité profil/CLI | Pas de profils d’optimisation configurables |
| Pass manager, analyses et invalidation | Non implémentés |
| Vérification d’IR après passe | Non implémentée |
| Constant folding et propagation Vitte sur AST/IR | Non implémentés comme passes; l’évaluation de constantes de sémantique existe |
| Simplification, branches, DCE/DSE, CSE, inlining, appels terminaux | Aucune passe Vitte identifiée; certaines passes similaires existent dans QBE |
| Optimisations de boucles, intervalles, alias et échappement | Non implémentées dans Vitte |
| Optimisation de tableaux, chaînes, agrégats, génériques, mémoire | Aucune passe dédiée identifiée |
| LTO, cache, incrémentalité, construction parallèle | Non implémentés |
| Statistiques d’optimisation | Aucun compteur Vitte; les durées du benchmark sont mesurées par le script |

Il serait incorrect de documenter des niveaux avant qu’ils activent des
ensembles de passes distincts et vérifiés. En particulier, un futur `-O0`
devra préciser que les transformations internes de QBE restent actives si son
interface ne permet pas de les désactiver.

## Validation réalisée

- `make` : succès, les cibles de build étaient déjà à jour.
- `python3 -m py_compile benchmarks/compiler/measure.py scripts/vitte_cli.py` : succès.
- `vitte bench compiler --iterations 11 --json …` : succès sur Apple Silicon; l’exécutable résultant s’exécute correctement.
- `sh tests/cli/run .bin/vittec` : succès après intégration du point d’entrée et validation du JSON.
- `make check` : 16 groupes passent et 4 échouent. Les échecs sont `semantic`, `compiler-language`, `qbe-native` et `stdlib`, à cause de problèmes de compilation existants dans `package/core/numeric.vitl` et `package/core/arithmetic.vitl` : retours après boucles sans fin (`E0300`) et initialisations entières vers `f64` refusées (`E0401`). Ces erreurs bloquent les suites positives correspondantes avant comparaison d’optimisations.

Aucun test différentiel entre niveaux `-O`, test d’optimiseur, fuzzing des
passes, comparaison interlangage, essai multiplateforme, mesure de mémoire ou
test de régression de performance n’est revendiqué : ces niveaux et passes
n’existent pas dans cette version.

## Limitations restantes et ordre de travail

Les prochaines étapes doivent commencer par rendre les suites de compilation
positives reproductibles, puis ajouter un vérificateur IR et un pass manager
minimal sans réimplémenter les transformations QBE. Chaque passe candidate
devra disposer de tests sémantiques et différentiels avant d’être exposée via
un niveau `-O`. Les profils, le cache, l’incrémentalité et le parallélisme
doivent suivre avec des mesures de temps et de mémoire froids/chauds.

Il manque encore notamment : des fixtures représentatives de grandes
applications, un générateur de workloads reproductibles, les mesures mémoire,
des statistiques par phase du frontend et du linker, des tests comparatifs
avec les autres langages, des builds Linux/Windows et macOS Intel, une matrice
de compatibilité QBE, une analyse d’impact sur les informations de débogage,
un historique de résultats CI et une documentation de chaque passe réellement
disponible.

**Conclusion d’état :** la phase de référence mesurée et le point d’entrée de
benchmark sont en place. Le système d’optimisation Vitte demandé reste à
implémenter; aucun gain de performance post-optimisation n’est revendiqué.
