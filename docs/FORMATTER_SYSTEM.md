# Vitte formatter system

## État

Le dépôt contient `vitte-fmt`, un formateur natif en C et la commande
`vitte fmt`. Il s’appuie sur le lexer et le parseur du compilateur et conserve
le texte des tokens plutôt que de régénérer le programme depuis un AST qui ne
contient pas les commentaires. Il ne modifie ni la grammaire, ni l’AST, ni le
backend LLVM.

La version vérifiée dans ce checkout est celle de `VERSION`. La compilation et
les tests rapportés ici ont été exécutés sur macOS Apple Silicon. Linux et
Windows natif n’ont pas été validés par cette exécution.

## Architecture réelle

- `include/lex.h` ajoute des offsets source en octets, et
  `src/lex.c::lex_init_formatter` utilise le même lexer en autorisant une
  indentation d’entrée non canonique afin de pouvoir la normaliser. Le chemin
  normal `lex_init` conserve les règles strictes du compilateur.
- `formatter/formatter.c` valide le source, récupère les tokens et leur
  indentation, formate le texte ligne par ligne, puis demande au parser de
  valider le résultat. Les erreurs du parser terminent le processus; la
  validation est donc isolée dans un processus enfant afin de préserver les
  fichiers et permettre la poursuite d’un lot.
- Le moteur compare les séquences de tokens significatifs et de layout
  `NEWLINE`/`INDENT`/`DEDENT`. Le texte brut de chaque token reste identique,
  sauf l’espacement d’un import dont le chemin interné est comparé. Les
  littéraux, opérateurs, noms, types et ordre des déclarations ne sont pas
  reconstruits ni réordonnés.
- `formatter/main.c` implémente l’interface CLI POSIX, les répertoires
  récursifs, les diffs, le stdin et les écritures temporaires avec vérification
  de concurrence.
- `lsp/server.c` appelle `vitte_format_source` pour le document ouvert en
  mémoire et retourne un TextEdit complet sans écrire sur disque.
- `scripts/vitte fmt` lance le même exécutable.

Le mécanisme de conservation des tokens et la validation parser réduisent le
risque d’une réécriture sémantique; aucun calcul d’AST indépendant ni test de
comportement à l’exécution n’est prétendu comme preuve supplémentaire.

## Règles produites

- Quatre espaces par niveau de bloc; tabs d’indentation convertis en espaces.
- Un espace autour des opérateurs binaires, des comparaisons, des mots
  opérateurs et des affectations; pas d’espace avant virgule, deux-points,
  délimiteur fermant ou marqueur de nullabilité.
- Un espace après virgule et deux-points. Les appels, indexations, crochets et
  parenthèses existants sont conservés.
- Les imports sont écrits `#import <chemin>` sans changer le chemin ni l’ordre.
- Les lignes vides excessives sont réduites à deux; les espaces de fin de
  ligne sont retirés; une nouvelle ligne finale est ajoutée aux fichiers non
  vides.
- Les fins de ligne existantes (LF, CRLF ou CR) sont préservées ligne par
  ligne. UTF-8 et BOM UTF-8 sont pris en charge.
- Le corps de chaque commentaire, les chaînes et les représentations
  numériques sont copiés depuis les octets source. L’indentation autour d’un
  commentaire peut être normalisée.

Les opérateurs `<` et `>` sont espacés comme comparateurs. Les espaces dans
les constructions génériques sont autorisés par le parser et ne modifient pas
leur tokenisation. Les parenthèses, les éléments de tableaux, les imports et
les déclarations ne sont jamais réordonnés.

## Commandes

```sh
vitte fmt [OPTIONS] [FICHIER|RÉPERTOIRE ...]
vitte-fmt [OPTIONS] [FICHIER|RÉPERTOIRE ...]
cat main.vit | vitte fmt --stdin --path main.vit
```

- Sans chemin, la commande parcourt récursivement le répertoire courant.
- Un dossier fourni est parcouru récursivement. `.git`, `.vitte`, `.cache`,
  `build`, `dist`, `vendor`, `generated`, `node_modules`, `target` et `deps`
  sont exclus; aucun lien symbolique de dossier n’est suivi.
- `--check` ne modifie pas les fichiers et retourne 1 lorsqu’un formatage est
  nécessaire.
- `--diff` montre une diff unifiée sans écrire. La sortie n’est pas colorisée.
- `--stdout` écrit le résultat d’un seul fichier vers stdout.
- `--stdin` lit stdin et écrit seulement le code formaté sur stdout. `--path`
  choisit le nom virtuel utilisé dans les diagnostics.
- `--verbose`, `--quiet`, `--help` et `--version` sont disponibles.

Codes de retour : 0 succès, 1 fichiers différents en mode `--check`, 2 erreur
d’accès ou erreur interne, 3 source syntaxiquement invalide, 4 validation de
sûreté refusée. Les modes `--check` et `--diff` ne touchent jamais au fichier.

## Écritures et préservation

Avant un remplacement, le formateur lit et parse le fichier, calcule le
résultat, reparse celui-ci, puis compare les séquences de tokens et de layout.
Le remplacement passe par un fichier temporaire dans le même répertoire,
conserve les bits de mode, synchronise le contenu et vérifie que le fichier
source n’a pas changé depuis sa lecture. Les sources invalides restent
intactes.

Les ACL, attributs étendus, propriétaire, liens physiques et métadonnées
spécifiques au système ne sont pas préservés par le remplacement atomique.
Une modification concurrente après la dernière vérification mais avant le
`rename` reste une limite de la primitive POSIX utilisée.

La validation garantit une séquence lexicale et de layout identique qui passe
le même parser. Elle ne lance pas `vittec` en compilation complète, le backend
le backend LLVM, l’éditeur de liens ou le programme. Une équivalence observable à
l’exécution n’a donc pas été mesurée.

## Configuration et limites

Aucun fichier de configuration n’est lu pour le moment. Les règles sont
fixées à quatre espaces et au style Vitte. La largeur de ligne de 100
caractères est une cible éditoriale seulement et n’est pas encore mesurée ou
appliquée. Le moteur ne reformate pas les expressions en plusieurs lignes,
n’offre pas de sélection de plage, de formatage à la frappe ou de fichier
`.vittefmtignore`. Les lignes déjà multilignes sont conservées; leur
indentation de continuation est basée sur la profondeur des délimiteurs.

Les erreurs du parseur sont affichées sur stderr. Les fichiers partiellement
valides ne sont pas formatés. Les commentaires multilignes n’existent pas
dans la grammaire vérifiée; tout commentaire supporté est préservé comme texte
source.

## Serveur LSP natif

Le serveur C annonce `documentFormattingProvider` et gère
`textDocument/formatting` pour les documents ouverts. Le TextEdit remplace le
document complet et utilise l’encodage de position UTF-8, UTF-16 ou UTF-32
négocié. Il n’annonce pas `rangeFormatting` ou `onTypeFormatting`.

## Tests observés

Sur macOS arm64, tests/formatter/run.py passe et couvre les snapshots de
déclarations, génériques, pointeurs, tableaux et contrôle de flux, la
vérification, le diff, le stdin, l’idempotence, le rejet des sources
syntaxiquement invalides et UTF-8 invalides sans écriture, les commentaires,
Unicode, LF/CRLF/CR, tabs, BOM, permissions et exclusions récursives. Il
exécute aussi 64 variantes déterministes d’espacement et d’indentation et
vérifie leur idempotence. Quand LLVM et le pilote sont disponibles, le test compile et
exécute les versions avant/après d’un programme utilisant putchar; les codes
de sortie, stdout et stderr sont comparés. Ce test a passé localement avec
stdout = H et un code de sortie nul.

tests/lsp/run.py passe, y compris le TextEdit de formatage et la convention
UTF-16. make check compile tous les binaires mais la suite complète se termine
avec quatre échecs préexistants dans semantic, compiler-language, llvm-native
et stdlib, liés aux erreurs sémantiques de package/core/numeric.vitl,
tests/vitte/array_algorithms.vit et package/core/arithmetic.vitl; les tests
formatter et LSP réussissent.

Le parcours sans écriture de package/ a trouvé quatre sources parser-valides qui
ne sont pas encore conformes au style. package/core/nullable.vitl est rejeté
par le parser actuel à extern proc abort(); il n’a pas été modifié. Le
reformatage global de la bibliothèque n’a donc pas été appliqué.

Le microbenchmark reproductible se lance avec
`python3 tests/formatter/benchmark.py .bin/vitte-fmt`. Il lance
`vitte-fmt --stdout` douze fois par source et mesure le temps mur de chaque
processus avec `time.perf_counter`. La dernière médiane observée est de
46,21 ms sur `numeric.vitl` (70 996 octets, 1,47 MiB/s) et de 38,72 ms sur
`allocator.vitl` (52 141 octets, 1,28 MiB/s), sur macOS arm64. Ces deux fichiers passent donc
l’objectif indicatif de 50 ms, sans constituer une garantie pour tous les
projets. La mémoire n’a pas été mesurée. Aucun fuzzing guidé par couverture
n’a été réalisé. Le test d’exécution avant/après couvre un programme minimal;
il ne constitue pas une preuve pour tous les programmes et effets possibles.

## Plateformes et installateurs

| Plateforme | État observé |
| --- | --- |
| macOS arm64 | Compilé avec le compilateur C local; tests du moteur et du protocole LSP exécutés. |
| macOS x86_64 | Code POSIX prévu, mais compilation et exécution non testées. |
| Linux x86_64, arm64, riscv64 | Code POSIX prévu; aucun build Linux dans cette validation. |
| FreeBSD | Non testé. |
| Windows natif | Non pris en charge par ces sources : `fork`, `pipe`, `mkstemp`, `lstat`, `fsync` et `rename` supposent l’API POSIX. WSL utilise le binaire Linux, pas un formatage natif Windows. |

`make all`, `make install` et l’installateur macOS incluent `vitte-fmt`.
L’installateur Linux installe les sorties de `make install` sur une machine où
le build a été réalisé. La distribution Windows native ne peut pas inclure un
formateur natif avant qu’un build Windows compatible soit développé et testé.

Le site public n’a pas été déployé. Aucun binaire autonome ni somme de release
n’a été publié.

## Fichiers ajoutés ou adaptés

- Moteur : `formatter/main.c`, `formatter/formatter.c`,
  `formatter/formatter.h`.
- Métadonnées de tokens : `include/lex.h`, `src/lex.c`.
- CLI/build : `scripts/vitte`, `scripts/vitte_cli.py`, `Makefile`.
- LSP : `lsp/server.c`, `tests/lsp/run.py`.
- Tests : `tests/formatter/run.py`, intégration de la suite infrastructure.
- Documentation : `FORMATTER_SYSTEM.md`, `docs/formatter/`, `CLI_SYSTEM.md`,
  `LSP_SYSTEM.md`.
