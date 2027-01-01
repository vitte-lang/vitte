# Bibliothèque standard Vitte

## État au 17 décembre 2026

Les sources de bibliothèque sont regroupées dans `package/`. Le répertoire `std` du checkout est un lien de compatibilité vers `package`; les nouvelles installations copient les sources vers `lib/vitte/package`. Le pilote `vitte` cherche ce nouvel emplacement et garde un repli pour les anciennes installations sous `lib/vitte/std`.

La bibliothèque est en développement progressif. Les fonctionnalités décrites comme disponibles correspondent à du code `.vitl` ou à des appels natifs réellement présents et vérifiés. Les autres familles de la spécification sont encore absentes.

## Importation

Les chemins suivants fonctionnent avec le pilote du checkout et après une installation :

```vitte
#import <core>
#import <core/array>
#import <io>
#import <io/reader>
#import <math>
```

Le résolveur accepte un fichier `.vitl` direct ou, si aucun module conventionnel n’existe, agrège les déclarations des fichiers `.vitl` immédiatement contenus dans le répertoire importé. Aucun module d’initialisation n’est requis et la résolution ne contient pas de liste de packages codée en dur. La recherche directe par `vittec` nécessite que la racine `package/` soit fournie dans `VITTE_PATH`.

## Inventaire des packages demandés

| Package | État | Fonctionnalités présentes |
| --- | --- | --- |
| `core` | Partiel | Types, comparaisons, limites, conversions élargissantes, opérations arithmétiques vérifiées/saturantes/modulaires, pointeurs, nullabilité, assertions et helpers de tableaux fixes. |
| `collections` | Absent | Aucun vecteur, liste, dictionnaire ou conteneur dynamique. |
| `mem` | Absent | Les fichiers du répertoire sont des placeholders sans déclarations; aucun API `mem` n’est exposé. |
| `math` | Partiel | Racine carrée, valeur absolue, arrondi, sinus/cosinus, exponentielle/logarithme, puissance en f64, min/max i32. |
| `string` | Partiel | Égalité, chaîne vide, longueur UTF-8 en octets, préfixe et sous-chaîne. |
| `io` | Partiel | Descripteurs, stdin/stdout/stderr, fichiers, pipes, lecture/écriture partielles, buffers fournis par l’appelant, seek/tell, binaire endian, scanner, formatage typé, UTF-8 et helpers ANSI conditionnels. Voir `package/io/README.md` pour les contrats et limites. |
| `fs` | Partiel | Existence, taille, écriture de texte et suppression de fichier. |
| `os` | Partiel | PID, présence d’une variable d’environnement et sortie du processus. |
| `time` | Partiel | Secondes et millisecondes Unix via l’horloge murale. |
| `net` | Absent | Aucun socket, DNS, HTTP ou TLS. |
| `sync` | Absent | Aucun mutex, sémaphore, barrière, condition ou canal. |
| `thread` | Absent | Aucun thread, pool ou tâche. |
| `encoding` | Absent | Aucun encodeur Base64, hexadécimal, binaire ou URL. |
| `serialization` | Absent | Aucun parseur JSON, XML, CSV, TOML ou INI. |
| `crypto` | Absent | Aucun algorithme fourni; la génération aléatoire cryptographique n’est pas implémentée. |
| `compression` | Absent | Aucun GZIP, DEFLATE, ZIP ou TAR. |
| `ffi` | Partiel | Les déclarations `extern proc` et l’édition de liens C sont utilisées par les modules existants; aucune couche ABI générique ou chargement dynamique. |
| `debug` | Absent | Aucun traçage, journal ou inspecteur. |
| `testing` | Absent | Le dépôt a des tests du compilateur et des exemples, mais aucun framework de tests Vitte importable. |
| `system` | Absent | Aucune API CPU, endian, architecture ou mémoire système dédiée. |

Les API historiques ont été réparties dans des fichiers spécialisés; les imports `#import <core>` et `#import <array>` continuent de fonctionner sans garder un gros `core.vitl`.

## Détail du noyau

Le parser accepte maintenant les types primitifs déjà définis par le backend : `i8`, `i16`, `i32`, `i64`, `int`, `u8`, `u16`, `u32`, `u64`, `uint`, `uintptr`, `rune`, `size`, `f32`, `f64`, `Bool`, `String` et `Unit`. Le module `core/types` fournit identité et égalité pour ces types. Les opérations numériques restent toutefois majoritairement limitées à i32/i64/u32/u64 et f32/f64.

| Fichier | API ou capacité | Limites |
| --- | --- | --- |
| `core/types.vitl` | Identité et égalité des types primitifs, égalité/chaîne vide | `rune` est compilable mais le langage n’a pas encore de littéral rune ou d’indexation de chaîne pour le tester avec une valeur réelle.
| `core/comparison.vitl` | Comparaisons des types primitifs et égalité de chaînes | Pas d’ordre total générique ni de comparaison Unicode normalisée.
| `core/limits.vitl` | Bornes i32/i64/u32/u64 et limites f32/f64 | Pas de constantes exhaustives pour chaque type ni de construction portable de bornes de `int`, `size` et `uintptr`.
| `core/numeric.vitl` | Min/max, valeur absolue, clamp, arithmétique vérifiée/saturante, division/restes vérifiés, tests IEEE | Plusieurs API uniquement i32/i64/u32/u64/f32/f64; ordre des valeurs NaN décrit ci-dessous.
| `core/arithmetic.vitl` | API publiques historiques pour les opérations numériques ci-dessus | Les fonctions restent spécialisées par type; aucun générique numérique.
| `core/conversion.vitl` | Élargissements i32→i64, u32→u64, f32→f64; conversion entière signée/non signée vers f64 avec arrondi binary64 | Pas de casts explicites ni de conversion réelle f64→entier; les fonctions `_fits_*` ne font que valider la plage.
| `core/array.vitl` | API historique conservée pour i32[4] et i32[2][3]; opérations à longueur explicite sur `i32[]`; recherches, comptage, sommes, égalité, accès/modification contrôlés, tri stable et heapsort, rotations, inversion, copie/déplacement, extraction, concaténation/fusion, filtrage par égalité, ajout scalaire vérifié, déduplication, union/intersection/différence triées et opérations matricielles aplaties | API dynamique encore spécialisée en i32; la longueur est fournie par l'appelant; pas de génériques, dimensions constantes génériques, allocation ou retour de slice possédé.
| `core/algorithm.vitl` | Façade de compatibilité pour les algorithmes de tableau historiques | Les nouvelles opérations à longueur explicite résident directement dans `core/array.vitl`.
| `core/memory.vitl` | Allocation, realloc/free, copie/déplacement/remplissage d’octets, comparaisons, tailles, alignement, plages et curseurs | Les opérations natives portent sur des pointeurs d’octets; l’appelant gère les durées de vie et tailles réelles.
| `core/allocation.vitl` | Façade vérifiée pour allocation, allocation zéro, alignement, realloc et libération | Stockage exposé sous forme `u8?`; conversions vers des pointeurs typés ne sont pas fournies.
| `core/slice.vitl`, `core/iterator.vitl` | Descripteurs génériques et accès/itération contrôlés sur `i32[]` | Pas de procédure générique, de constructeur de sous-slice ni de retour d’une slice possédée.
| `core/option.vitl`, `core/result.vitl` | Formes génériques de stockage, helpers `i32`, `i64` et `String` pour Option; helpers `i32` pour Result | Les procédures génériques ne sont pas prises en charge; les champs d’une valeur absente/erreur restent stockés et doivent être ignorés selon le tag.
| `core/error.vitl` | Codes d’erreur communs, classification et nom lisible | Pas de chaînage de causes ou de traces d’erreur.
| `core/bits.vitl` | Test, set, clear, toggle, population count et rotations pour `u32` | Implémenté par arithmétique, O(32); pas d’opérateurs bit à bit ni d’API `u64`.
| `core/atomic.vitl` | Load/store/exchange/CAS/fetch-add/sub séquentiellement cohérents pour i32/i64 | Dépend des builtins atomiques Clang/GCC dans le runtime; sur les autres compilateurs le runtime renvoie `UNSUPPORTED`. Toute lecture concurrente doit employer cette API.
| `core/pointer.vitl`, `core/nullable.vitl` | Déréférencement et échange i32, pointeurs imbriqués, tests null sur quelques formes | Pas d’arithmétique de pointeur, raffinement après test, durée de vie ou propriété exclusive.
| `core/assert.vitl`, `core/boolean.vitl` | Assertion native et opérations booléennes | L’assertion termine le processus en cas d’échec.

Les API historiques de tableaux restent disponibles. Les procédures suffixées `_i32_4` et `_i32_2x3` préservent leurs signatures; leurs réductions, comparaisons, rotations, inversions et tri délèguent désormais aux boucles de l’API commune. Le tri stable historique délègue à l’insertion stable, O(n²), au lieu du tri à bulles.

La syntaxe de type `T[]` représente maintenant une slice avec le layout interne déjà pris en charge par le compilateur. La primitive `core_slice_length(value)` lit la longueur réelle d'un tableau ou d'une slice; elle est intégrée au compilateur et accepte tous les types d'éléments. Les procédures `core_array_*_i32` opèrent sur un préfixe dont la longueur est fournie par l'appelant, puis vérifient que cette longueur tient dans la slice. Les paramètres pointeur `output` doivent être non nuls. Les copies, extractions et concaténations exigent des zones qui ne se chevauchent pas; `core_array_move_i32` gère les slices i32 qui se chevauchent et commencent sur une frontière d'élément. `core_array_sum_i32` conserve l'addition `i32` non vérifiée; `core_array_try_sum_i32` et `core_matrix_sum_i32` signalent le dépassement sans modifier le résultat de sortie.

L’API à longueur explicite contient : `core_array_length_i32`, `core_array_index_i32` (sentinelle `length` si absent), `core_array_contains_i32`, `core_array_count_i32`, `core_array_equal_i32`, `core_array_try_get_i32`, `core_array_try_set_i32`, `core_array_sum_i32`, `core_array_try_sum_i32`, `core_array_try_min_i32`, `core_array_is_sorted_i32`, `core_array_binary_search_i32` (entrée triée, première occurrence, même sentinelle), `core_array_reverse_range_i32` (bornes validées), `core_array_reverse_i32`, `core_array_rotate_left_i32`, `core_array_rotate_right_i32`, `core_array_sort_stable_i32` (insertion), `core_array_sift_down_i32`, `core_array_sort_i32` (heapsort), `core_array_copy_i32`, `core_array_move_i32` (chevauchement aligné pris en charge), `core_array_extract_i32`, `core_array_concat_i32`, `core_array_merge_sorted_i32`, `core_array_set_union_sorted_i32`, `core_array_set_intersection_sorted_i32`, `core_array_set_difference_sorted_i32`, `core_array_filter_not_equal_i32`, `core_array_try_add_i32_in_place`, `core_array_deduplicate_sorted_i32`, `core_matrix_sum_i32` et `core_matrix_transpose_square_i32`. Les complexités et préconditions sont documentées près de chaque procédure dans le fichier source. La matrice doit être fournie aplatie en ordre de lignes; la transposition en place n’accepte que les matrices carrées.

Les algorithmes de comparaison, ordre, réduction, copie et tri restent limités aux i32: il n’existe pas encore de procédures génériques, de paramètres constants génériques ni d’inférence des types/dimensions. Les slices ne fournissent pas encore de constructeur de sous-slice ni de retour d’un buffer possédé. Le filtrage de tableaux ne prend qu’une valeur d’exclusion, la transformation ne prend qu’un delta i32 vérifié et les opérations ensemblistes exigent des entrées triées (intersection/différence exigent en plus des valeurs uniques). Le filtrage par callback, map générique, réduction avec callback, opérations génériques sur ensembles, reshape et transposition rectangulaire allouée restent à faire. Le déplacement traite le chevauchement élément par élément, mais des sous-slices permettant de tester les recouvrements partiels ne sont pas encore constructibles en Vitte. Les opérations atomiques ne prennent en charge que i32/i64 et reposent sur Clang/GCC; les procédures génériques, les opérateurs bit à bit et le raffinement de pointeur restent absents.

Pour les min/max flottants, les fonctions actuelles appliquent des comparaisons ordonnées : si le premier opérande est NaN, le second est renvoyé; si le second est NaN, il est renvoyé. `*_MIN_NORMAL` est la plus petite valeur positive normale, pas la plus petite sous-normale. Les littéraux sous-normaux sont refusés par le lexer.

## Détail math

Le monolithe `math/math.vitl` a été réparti en `math/arithmetic.vitl`, `math/algebra.vitl`, `math/trigonometry.vitl`, `math/exponential.vitl` et `math/logarithm.vitl`. `#import <math>` agrège leurs déclarations. Les fonctions transcendantes délèguent à `libm`; elles opèrent en `f64`, sans conversions numériques génériques ni vérification additionnelle des domaines.

## Dépendances natives et portabilité

- Les procédures transcendantes de `math` sont liées à la bibliothèque mathématique C (`libm`).
- `fs`, `os`, `string`, `time` et `io` appellent des fonctions natives du runtime C. `io` utilise `read`/`write`/`open`/`pipe`/`lseek` et `ioctl` sous POSIX; une branche CRT Windows existe sans validation Windows.
- Les builds natifs utilisent le backend LLVM, un compilateur C et un éditeur de liens adaptés à l’hôte. Le backend LLVM n’abaisse pas encore toutes les fonctionnalités du langage.
- Les primitives du runtime dépendent de la cible testée. Cette bibliothèque n’atteste pas à elle seule une compatibilité Windows native; voir `installer/windows/README.md`.
- Aucun code TLS, chiffrement ou compression n’est simulé et aucune dépendance tierce correspondante n’est embarquée.

## Compatibilité avec le backend LLVM

Le contrôle frontend et l’exécution native sont deux étapes distinctes. Sur le
backend LLVM actuel, les exemples natifs du dépôt donnent cette limite :

| Exemple | Résultat AOT observé | Motif |
| --- | --- | --- |
| `core` | Non pris en charge | Types pointeur dans les API mémoire, allocation et atomiques. |
| `io` | Non pris en charge | Pointeurs et slices passés aux fonctions externes. |
| `math` | Non pris en charge | Types slice dans les routines mathématiques utilisées. |
| `string` | Non pris en charge | Pointeurs et signatures externes avec `String`. |
| `array` | Non pris en charge | Types pointeur dans le module importé. |
| `fs`, `os` | Rejet explicite | Fonctions externes avec `String` passé par valeur, ABI non implémentée. |
| `time` | Construit | Les fonctions natives utilisées par l’exemple ont des paramètres et résultats scalaires. |
| `mem` | Construit sans API | L’exemple confirme que l’import vide se résout; le package ne fournit pas de déclarations. |

Les interfaces publiques Vitte restent en place. Le backend rejette maintenant
les signatures externes ou exportées qui passeraient `String` par valeur au
lieu d’émettre un agrégat dont le classement selon l’ABI C varie avec la cible.
Le support des pointeurs, slices, tableaux et bridges C reste un travail du
backend. `make llvm-abi-check` vérifie les scalaires pris en charge et le rejet
du passage de `String` par valeur.

## Installation

`make install` installs the compiler, command-line tools, hosted runtime sources,
package manager, documentation, examples, and editor resources. It does not
copy `.vitl` package sources. Use `vitte install NAME` to add a package with a
compatible release from the configured registry. The official registry lists
Core `1.0.0`, IO `0.1.0`, and Math `0.1.0` as signed source releases. IO and
Math depend on Core `^1.0.0`; their platform and architecture arrays are empty,
while Core declares macOS AArch64. A registry release is not a precompiled
library or proof of native portability. A source checkout can also resolve
`package/core`, `package/io`, and `package/math` through its module path.

The Linux and macOS installer verifier compiles and runs a package-free native
program. Windows native compilation remains unsupported and has no validated
native installer payload.

## Validation

- Core: 24 of 24 source modules pass the frontend package check.
- IO: 20 of 20 source modules pass the frontend package check. The module tree
  includes `buffered_writer.vitl`.
- Math: 53 of 53 source modules pass the frontend package check.
- Across all 337 `.vitl` files, the 102 modules that contain declarations pass
  frontend checking. The other 235 files are comment-only placeholders in
  `collections`, `mem`, and the extended `os`, `string`, and `time` trees; they
  correctly report that the module contains no declarations.
- The current LLVM AOT backend builds the scalar `time` example. The `core`,
  `io`, `math`, `string`, `array`, `fs`, and `os` examples stop at the feature
  boundary in the table above. A frontend pass does not imply an AOT pass.
- The C runtime tests cover EOF, truncation, files and seeking, broken pipes,
  numeric limits, binary data, overlap, UTF-8 edge cases, time helpers, and PTY
  terminal sequences and dimensions; the runtime C test and memory C test pass
  on the local macOS ARM64 host. `make llvm-native-check` and `make
  llvm-abi-check` also pass on this host; the ABI target compiles and links the
  public header from C++ as well as checking scalar calls and unsupported
  aggregate signatures.
- Package builds currently create deterministic source archives. They do not
  produce architecture-specific compiled library artifacts. IO and Math now
  have published signed source archives; their registry manifests do not
  declare platform or architecture support.

Benchmark results are specific to their recorded host and workload. They do not
replace measurements of application workloads. Native tests using UBSan do not
replace a memory audit or concurrency testing. Raw pointer validity and bounds
remain the caller's responsibility; invalid array access aborts the process.

## Inventaire exact des fonctions déclarées

Les signatures ci-dessous sont extraites automatiquement des sources `.vitl` suivies dans `package/`. Les déclarations `extern proc` représentent des dépendances natives; une procédure ne signifie pas que son domaine entier est couvert.

### `array/array.vitl`

```vitte
proc length_i32_4(values: i32[4]) -> i32
proc sum_i32_4(values: i32[4]) -> i32
proc contains_i32_4(values: i32[4], value: i32) -> Bool
proc reverse_i32_4(values: i32[4]) -> i32[4]
```

### `core/algorithm.vitl`

```vitte
proc length_i32_4(values: i32[4]) -> i32
proc sum_i32_4(values: i32[4]) -> i32
proc contains_i32_4(values: i32[4], value: i32) -> Bool
proc reverse_i32_4(values: i32[4]) -> i32[4]
proc rotate_left_i32_4(values: i32[4]) -> i32[4]
proc rotate_right_i32_4(values: i32[4]) -> i32[4]
proc equal_i32_4(left: i32[4], right: i32[4]) -> Bool
proc index_i32_4(values: i32[4], value: i32) -> i32
proc count_i32_4(values: i32[4], value: i32) -> i32
proc min_element_i32_4(values: i32[4]) -> i32
proc max_element_i32_4(values: i32[4]) -> i32
proc is_sorted_i32_4(values: i32[4]) -> Bool
proc sort_i32_4(values: i32[4]) -> i32[4]
proc sum_i32_2x3(values: i32[2][3]) -> i32
proc transpose_i32_2x3(values: i32[2][3]) -> i32[3][2]
proc equal_i32_2x3(left: i32[2][3], right: i32[2][3]) -> Bool
```

### `core/arithmetic.vitl`

```vitte
proc min_i32(left: i32, right: i32) -> i32
proc min_i64(left: i64, right: i64) -> i64
proc min_u32(left: u32, right: u32) -> u32
proc min_u64(left: u64, right: u64) -> u64
proc min_f32(left: f32, right: f32) -> f32
proc min_f64(left: f64, right: f64) -> f64
proc max_i32(left: i32, right: i32) -> i32
proc max_i64(left: i64, right: i64) -> i64
proc max_u32(left: u32, right: u32) -> u32
proc max_u64(left: u64, right: u64) -> u64
proc max_f32(left: f32, right: f32) -> f32
proc max_f64(left: f64, right: f64) -> f64
proc absolute_i32(value: i32) -> i32
proc absolute_i32_saturating(value: i32) -> i32
proc try_absolute_i32(value: i32, result: *i32) -> Bool
proc add_i32_saturating(left: i32, right: i32) -> i32
proc try_add_i32(left: i32, right: i32, result: *i32) -> Bool
proc try_subtract_i32(left: i32, right: i32, result: *i32) -> Bool
proc subtract_i32_saturating(left: i32, right: i32) -> i32
proc try_multiply_i32(left: i32, right: i32, result: *i32) -> Bool
proc multiply_i32_saturating(left: i32, right: i32) -> i32
proc try_divide_i32(left: i32, right: i32, result: *i32) -> Bool
proc try_remainder_i32(left: i32, right: i32, result: *i32) -> Bool
proc clamp_i32(value: i32, minimum: i32, maximum: i32) -> i32
proc add_i64_saturating(left: i64, right: i64) -> i64
proc try_add_i64(left: i64, right: i64, result: *i64) -> Bool
proc try_subtract_i64(left: i64, right: i64, result: *i64) -> Bool
proc subtract_i64_saturating(left: i64, right: i64) -> i64
proc try_multiply_i64(left: i64, right: i64, result: *i64) -> Bool
proc multiply_i64_saturating(left: i64, right: i64) -> i64
proc try_divide_i64(left: i64, right: i64, result: *i64) -> Bool
proc try_remainder_i64(left: i64, right: i64, result: *i64) -> Bool
proc absolute_i64_saturating(value: i64) -> i64
proc try_absolute_i64(value: i64, result: *i64) -> Bool
proc add_u32_modular(left: u32, right: u32) -> u32
proc add_u64_modular(left: u64, right: u64) -> u64
proc subtract_u32_modular(left: u32, right: u32) -> u32
proc subtract_u64_modular(left: u64, right: u64) -> u64
proc multiply_u32_modular(left: u32, right: u32) -> u32
proc multiply_u64_modular(left: u64, right: u64) -> u64
proc try_add_u32(left: u32, right: u32, result: *u32) -> Bool
proc try_add_u64(left: u64, right: u64, result: *u64) -> Bool
proc add_u32_saturating(left: u32, right: u32) -> u32
proc add_u64_saturating(left: u64, right: u64) -> u64
proc try_subtract_u32(left: u32, right: u32, result: *u32) -> Bool
proc try_subtract_u64(left: u64, right: u64, result: *u64) -> Bool
proc subtract_u32_saturating(left: u32, right: u32) -> u32
proc subtract_u64_saturating(left: u64, right: u64) -> u64
proc try_multiply_u32(left: u32, right: u32, result: *u32) -> Bool
proc try_multiply_u64(left: u64, right: u64, result: *u64) -> Bool
proc multiply_u32_saturating(left: u32, right: u32) -> u32
proc multiply_u64_saturating(left: u64, right: u64) -> u64
proc try_divide_u32(left: u32, right: u32, result: *u32) -> Bool
proc try_divide_u64(left: u64, right: u64, result: *u64) -> Bool
proc try_remainder_u32(left: u32, right: u32, result: *u32) -> Bool
proc try_remainder_u64(left: u64, right: u64, result: *u64) -> Bool
proc f32_is_nan(value: f32) -> Bool
proc f64_is_nan(value: f64) -> Bool
proc f64_is_finite(value: f64) -> Bool
proc f32_is_finite(value: f32) -> Bool
proc f32_is_infinite(value: f32) -> Bool
proc f64_is_infinite(value: f64) -> Bool
proc f32_is_subnormal(value: f32) -> Bool
proc f64_is_subnormal(value: f64) -> Bool
```

### `core/array.vitl`

```vitte
proc core_length_i32_4(values: i32[4]) -> i32
proc core_sum_i32_4(values: i32[4]) -> i32
proc core_contains_i32_4(values: i32[4], value: i32) -> Bool
proc core_reverse_i32_4(values: i32[4]) -> i32[4]
proc core_rotate_left_i32_4(values: i32[4]) -> i32[4]
proc core_rotate_right_i32_4(values: i32[4]) -> i32[4]
proc core_equal_i32_4(left: i32[4], right: i32[4]) -> Bool
proc core_index_i32_4(values: i32[4], value: i32) -> i32
proc core_count_i32_4(values: i32[4], value: i32) -> i32
proc core_min_element_i32_4(values: i32[4]) -> i32
proc core_max_element_i32_4(values: i32[4]) -> i32
proc core_is_sorted_i32_4(values: i32[4]) -> Bool
proc core_sort_i32_4(values: i32[4]) -> i32[4]
proc core_sum_i32_2x3(values: i32[2][3]) -> i32
proc core_transpose_i32_2x3(values: i32[2][3]) -> i32[3][2]
proc core_equal_i32_2x3(left: i32[2][3], right: i32[2][3]) -> Bool
```

### `core/assert.vitl`

```vitte
extern proc vitte_assert(condition: Bool)
proc core_assert(condition: Bool)
proc assert_true(condition: Bool)
```

### `core/boolean.vitl`

```vitte
proc core_boolean_not(value: Bool) -> Bool
proc core_boolean_equal(left: Bool, right: Bool) -> Bool
proc boolean_not(value: Bool) -> Bool
proc boolean_equal(left: Bool, right: Bool) -> Bool
```

### `core/comparison.vitl`

```vitte
proc equal_i32(left: i32, right: i32) -> Bool
proc equal_i8(left: i8, right: i8) -> Bool
proc equal_i16(left: i16, right: i16) -> Bool
proc equal_int(left: int, right: int) -> Bool
proc equal_rune(left: rune, right: rune) -> Bool
proc equal_size(left: size, right: size) -> Bool
proc equal_i64(left: i64, right: i64) -> Bool
proc equal_u32(left: u32, right: u32) -> Bool
proc equal_u8(left: u8, right: u8) -> Bool
proc equal_u16(left: u16, right: u16) -> Bool
proc equal_u64(left: u64, right: u64) -> Bool
proc equal_uint(left: uint, right: uint) -> Bool
proc equal_uintptr(left: uintptr, right: uintptr) -> Bool
proc equal_f32(left: f32, right: f32) -> Bool
proc equal_f64(left: f64, right: f64) -> Bool
proc string_equal(left: String, right: String) -> Bool
proc string_is_empty(value: String) -> Bool
```

### `core/conversion.vitl`

```vitte
proc core_i32_to_i64(value: i32) -> i64
proc core_u32_to_u64(value: u32) -> u64
proc core_f32_to_f64(value: f32) -> f64
proc i32_to_i64(value: i32) -> i64
proc u32_to_u64(value: u32) -> u64
proc f32_to_f64(value: f32) -> f64
```

### `core/limits.vitl`

```vitte
```

### `core/memory.vitl`

```vitte
proc core_zero_i32_4() -> i32[4]
proc core_copy_i32_4(values: i32[4]) -> i32[4]
proc core_memory_fill_i32_4(value: i32) -> i32[4]
proc core_memory_equal_i32_4(left: i32[4], right: i32[4]) -> Bool
proc core_memory_swap_i32(left: i32, right: i32) -> i32[2]
proc core_zero_i32_2x3() -> i32[2][3]
proc core_copy_i32_2x3(values: i32[2][3]) -> i32[2][3]
proc core_memory_fill_i32_2x3(value: i32) -> i32[2][3]
proc core_memory_equal_i32_2x3(left: i32[2][3], right: i32[2][3]) -> Bool
proc zero_i32_4() -> i32[4]
proc copy_i32_4(values: i32[4]) -> i32[4]
proc fill_i32_4(value: i32) -> i32[4]
proc memory_equal_i32_4(left: i32[4], right: i32[4]) -> Bool
proc memory_swap_i32(left: i32, right: i32) -> i32[2]
proc zero_i32_2x3() -> i32[2][3]
proc copy_i32_2x3(values: i32[2][3]) -> i32[2][3]
proc fill_i32_2x3(value: i32) -> i32[2][3]
proc memory_equal_i32_2x3(left: i32[2][3], right: i32[2][3]) -> Bool
```

### `core/nullable.vitl`

```vitte
proc core_pointer_is_null_i32(pointer: *const i32?) -> Bool
proc core_mut_pointer_is_null_i32(pointer: *i32?) -> Bool
proc core_pointer_is_null_box_i32(pointer: *const CoreBox<i32>?) -> Bool
proc core_pointer_is_null_nested_box_i32(pointer: *const CoreBox<CoreBox<i32>>?) -> Bool
proc pointer_is_null_i32(pointer: *const i32?) -> Bool
proc mut_pointer_is_null_i32(pointer: *i32?) -> Bool
proc pointer_is_null_box_i32(pointer: *const CoreBox<i32>?) -> Bool
proc pointer_is_null_nested_box_i32(pointer: *const CoreBox<CoreBox<i32>>?) -> Bool
```

### `core/numeric.vitl`

```vitte
proc core_min_i32(left: i32, right: i32) -> i32
proc core_min_i64(left: i64, right: i64) -> i64
proc core_min_u32(left: u32, right: u32) -> u32
proc core_min_u64(left: u64, right: u64) -> u64
proc core_min_f32(left: f32, right: f32) -> f32
proc core_min_f64(left: f64, right: f64) -> f64
proc core_max_i32(left: i32, right: i32) -> i32
proc core_max_i64(left: i64, right: i64) -> i64
proc core_max_u32(left: u32, right: u32) -> u32
proc core_max_u64(left: u64, right: u64) -> u64
proc core_max_f32(left: f32, right: f32) -> f32
proc core_max_f64(left: f64, right: f64) -> f64
proc core_absolute_i32(value: i32) -> i32
proc core_absolute_i32_saturating(value: i32) -> i32
proc core_try_absolute_i32(value: i32, result: *i32) -> Bool
proc core_add_i32_saturating(left: i32, right: i32) -> i32
proc core_try_add_i32(left: i32, right: i32, result: *i32) -> Bool
proc core_try_subtract_i32(left: i32, right: i32, result: *i32) -> Bool
proc core_subtract_i32_saturating(left: i32, right: i32) -> i32
proc core_try_multiply_i32(left: i32, right: i32, result: *i32) -> Bool
proc core_multiply_i32_saturating(left: i32, right: i32) -> i32
proc core_try_divide_i32(left: i32, right: i32, result: *i32) -> Bool
proc core_try_remainder_i32(left: i32, right: i32, result: *i32) -> Bool
proc core_clamp_i32(value: i32, minimum: i32, maximum: i32) -> i32
proc core_add_i64_saturating(left: i64, right: i64) -> i64
proc core_try_add_i64(left: i64, right: i64, result: *i64) -> Bool
proc core_try_subtract_i64(left: i64, right: i64, result: *i64) -> Bool
proc core_subtract_i64_saturating(left: i64, right: i64) -> i64
proc core_try_multiply_i64(left: i64, right: i64, result: *i64) -> Bool
proc core_multiply_i64_saturating(left: i64, right: i64) -> i64
proc core_try_divide_i64(left: i64, right: i64, result: *i64) -> Bool
proc core_try_remainder_i64(left: i64, right: i64, result: *i64) -> Bool
proc core_absolute_i64_saturating(value: i64) -> i64
proc core_try_absolute_i64(value: i64, result: *i64) -> Bool
proc core_add_u32_modular(left: u32, right: u32) -> u32
proc core_add_u64_modular(left: u64, right: u64) -> u64
proc core_subtract_u32_modular(left: u32, right: u32) -> u32
proc core_subtract_u64_modular(left: u64, right: u64) -> u64
proc core_multiply_u32_modular(left: u32, right: u32) -> u32
proc core_multiply_u64_modular(left: u64, right: u64) -> u64
proc core_try_add_u32(left: u32, right: u32, result: *u32) -> Bool
proc core_try_add_u64(left: u64, right: u64, result: *u64) -> Bool
proc core_add_u32_saturating(left: u32, right: u32) -> u32
proc core_add_u64_saturating(left: u64, right: u64) -> u64
proc core_try_subtract_u32(left: u32, right: u32, result: *u32) -> Bool
proc core_try_subtract_u64(left: u64, right: u64, result: *u64) -> Bool
proc core_subtract_u32_saturating(left: u32, right: u32) -> u32
proc core_subtract_u64_saturating(left: u64, right: u64) -> u64
proc core_try_multiply_u32(left: u32, right: u32, result: *u32) -> Bool
proc core_try_multiply_u64(left: u64, right: u64, result: *u64) -> Bool
proc core_multiply_u32_saturating(left: u32, right: u32) -> u32
proc core_multiply_u64_saturating(left: u64, right: u64) -> u64
proc core_try_divide_u32(left: u32, right: u32, result: *u32) -> Bool
proc core_try_divide_u64(left: u64, right: u64, result: *u64) -> Bool
proc core_try_remainder_u32(left: u32, right: u32, result: *u32) -> Bool
proc core_try_remainder_u64(left: u64, right: u64, result: *u64) -> Bool
proc core_f32_is_nan(value: f32) -> Bool
proc core_f64_is_nan(value: f64) -> Bool
proc core_f64_is_finite(value: f64) -> Bool
proc core_f32_is_finite(value: f32) -> Bool
proc core_f32_is_infinite(value: f32) -> Bool
proc core_f64_is_infinite(value: f64) -> Bool
proc core_f32_is_subnormal(value: f32) -> Bool
proc core_f64_is_subnormal(value: f64) -> Bool
```

### `core/pointer.vitl`

```vitte
proc core_pointer_read_i32(pointer: *const i32) -> i32
proc core_pointer_write_i32(pointer: *i32, value: i32)
proc core_pointer_read_nested_i32(pointer: **i32) -> i32
proc core_pointer_read_nested_nested_i32(pointer: ***i32) -> i32
proc core_pointer_equal_i32(left: *const i32, right: *const i32) -> Bool
proc core_pointer_swap_i32(left: *i32, right: *i32)
proc core_pointer_identity_box_i32(pointer: *const CoreBox<i32>) -> *const CoreBox<i32>
proc core_pointer_identity_nested_box_i32(pointer: *const CoreBox<CoreBox<i32>>) -> *const CoreBox<CoreBox<i32>>
proc core_pointer_sum_i32_2x3(pointer: *const i32[2][3]) -> i32
proc pointer_read_i32(pointer: *const i32) -> i32
proc pointer_write_i32(pointer: *i32, value: i32)
proc pointer_read_nested_i32(pointer: **i32) -> i32
proc pointer_read_nested_nested_i32(pointer: ***i32) -> i32
proc pointer_equal_i32(left: *const i32, right: *const i32) -> Bool
proc pointer_swap_i32(left: *i32, right: *i32)
proc pointer_sum_i32_2x3(pointer: *const i32[2][3]) -> i32
proc pointer_identity_nested_box_i32(pointer: *const CoreBox<CoreBox<i32>>) -> *const CoreBox<CoreBox<i32>>
```

### `core/types.vitl`

```vitte
proc core_identity_i32(value: i32) -> i32
proc core_identity_i8(value: i8) -> i8
proc core_identity_i16(value: i16) -> i16
proc core_identity_i64(value: i64) -> i64
proc core_identity_int(value: int) -> int
proc core_identity_rune(value: rune) -> rune
proc core_identity_size(value: size) -> size
proc core_identity_u8(value: u8) -> u8
proc core_identity_u16(value: u16) -> u16
proc core_identity_u32(value: u32) -> u32
proc core_identity_u64(value: u64) -> u64
proc core_identity_uint(value: uint) -> uint
proc core_identity_uintptr(value: uintptr) -> uintptr
proc core_identity_f32(value: f32) -> f32
proc core_identity_f64(value: f64) -> f64
proc core_equal_i32(left: i32, right: i32) -> Bool
proc core_equal_i8(left: i8, right: i8) -> Bool
proc core_equal_i16(left: i16, right: i16) -> Bool
proc core_equal_i64(left: i64, right: i64) -> Bool
proc core_equal_int(left: int, right: int) -> Bool
proc core_equal_rune(left: rune, right: rune) -> Bool
proc core_equal_size(left: size, right: size) -> Bool
proc core_equal_u8(left: u8, right: u8) -> Bool
proc core_equal_u16(left: u16, right: u16) -> Bool
proc core_equal_u32(left: u32, right: u32) -> Bool
proc core_equal_u64(left: u64, right: u64) -> Bool
proc core_equal_uint(left: uint, right: uint) -> Bool
proc core_equal_uintptr(left: uintptr, right: uintptr) -> Bool
proc core_equal_f32(left: f32, right: f32) -> Bool
proc core_equal_f64(left: f64, right: f64) -> Bool
proc core_string_equal(left: String, right: String) -> Bool
proc core_string_is_empty(value: String) -> Bool
proc identity_i32(value: i32) -> i32
proc identity_i8(value: i8) -> i8
proc identity_i16(value: i16) -> i16
proc identity_i64(value: i64) -> i64
proc identity_int(value: int) -> int
proc identity_rune(value: rune) -> rune
proc identity_size(value: size) -> size
proc identity_u32(value: u32) -> u32
proc identity_u8(value: u8) -> u8
proc identity_u16(value: u16) -> u16
proc identity_u64(value: u64) -> u64
proc identity_uint(value: uint) -> uint
proc identity_uintptr(value: uintptr) -> uintptr
proc identity_f32(value: f32) -> f32
proc identity_f64(value: f64) -> f64
```

### `fs/fs.vitl`

```vitte
extern proc vitte_fs_exists(path: String) -> Bool
extern proc vitte_fs_file_size(path: String) -> i64
extern proc vitte_fs_write_text(path: String, contents: String) -> Bool
extern proc vitte_fs_remove(path: String) -> Bool
proc exists(path: String) -> Bool
proc file_size(path: String) -> i64
proc write_text(path: String, contents: String) -> Bool
proc remove(path: String) -> Bool
```

### `io/binary.vitl`

```vitte
extern proc vitte_io_read_i8(descriptor: i32, value: *i8) -> i32
extern proc vitte_io_read_u8(descriptor: i32, value: *u8) -> i32
extern proc vitte_io_read_i16(descriptor: i32, value: *i16, little_endian: Bool) -> i32
extern proc vitte_io_read_i32(descriptor: i32, value: *i32, little_endian: Bool) -> i32
extern proc vitte_io_read_i64(descriptor: i32, value: *i64, little_endian: Bool) -> i32
extern proc vitte_io_read_u16(descriptor: i32, value: *u16, little_endian: Bool) -> i32
extern proc vitte_io_read_u32(descriptor: i32, value: *u32, little_endian: Bool) -> i32
extern proc vitte_io_read_u64(descriptor: i32, value: *u64, little_endian: Bool) -> i32
extern proc vitte_io_read_f32(descriptor: i32, value: *f32, little_endian: Bool) -> i32
extern proc vitte_io_read_f64(descriptor: i32, value: *f64, little_endian: Bool) -> i32
extern proc vitte_io_read_bool(descriptor: i32, value: *Bool) -> i32
extern proc vitte_io_write_i8(descriptor: i32, value: i8) -> i32
extern proc vitte_io_write_u8(descriptor: i32, value: u8) -> i32
extern proc vitte_io_write_i16(descriptor: i32, value: i16, little_endian: Bool) -> i32
extern proc vitte_io_write_i32(descriptor: i32, value: i32, little_endian: Bool) -> i32
extern proc vitte_io_write_i64(descriptor: i32, value: i64, little_endian: Bool) -> i32
extern proc vitte_io_write_u16(descriptor: i32, value: u16, little_endian: Bool) -> i32
extern proc vitte_io_write_u32(descriptor: i32, value: u32, little_endian: Bool) -> i32
extern proc vitte_io_write_u64(descriptor: i32, value: u64, little_endian: Bool) -> i32
extern proc vitte_io_write_f32(descriptor: i32, value: f32, little_endian: Bool) -> i32
extern proc vitte_io_write_f64(descriptor: i32, value: f64, little_endian: Bool) -> i32
extern proc vitte_io_write_bool(descriptor: i32, value: Bool) -> i32
proc io_binary_read_i8(descriptor: i32, output: *i8) -> i32
proc io_binary_read_u8(descriptor: i32, output: *u8) -> i32
proc io_binary_read_i16(descriptor: i32, output: *i16, little_endian: Bool) -> i32
proc io_binary_read_i32(descriptor: i32, output: *i32, little_endian: Bool) -> i32
proc io_binary_read_i64(descriptor: i32, output: *i64, little_endian: Bool) -> i32
proc io_binary_read_u16(descriptor: i32, output: *u16, little_endian: Bool) -> i32
proc io_binary_read_u32(descriptor: i32, output: *u32, little_endian: Bool) -> i32
proc io_binary_read_u64(descriptor: i32, output: *u64, little_endian: Bool) -> i32
proc io_binary_read_f32(descriptor: i32, output: *f32, little_endian: Bool) -> i32
proc io_binary_read_f64(descriptor: i32, output: *f64, little_endian: Bool) -> i32
proc io_binary_read_bool(descriptor: i32, output: *Bool) -> i32
proc io_binary_write_i8(descriptor: i32, value: i8) -> i32
proc io_binary_write_u8(descriptor: i32, value: u8) -> i32
proc io_binary_write_i16(descriptor: i32, value: i16, little_endian: Bool) -> i32
proc io_binary_write_i32(descriptor: i32, value: i32, little_endian: Bool) -> i32
proc io_binary_write_i64(descriptor: i32, value: i64, little_endian: Bool) -> i32
proc io_binary_write_u16(descriptor: i32, value: u16, little_endian: Bool) -> i32
proc io_binary_write_u32(descriptor: i32, value: u32, little_endian: Bool) -> i32
proc io_binary_write_u64(descriptor: i32, value: u64, little_endian: Bool) -> i32
proc io_binary_write_f32(descriptor: i32, value: f32, little_endian: Bool) -> i32
proc io_binary_write_f64(descriptor: i32, value: f64, little_endian: Bool) -> i32
proc io_binary_write_bool(descriptor: i32, value: Bool) -> i32
```

### `io/buffer.vitl`

```vitte
proc io_buffer_append(destination: u8[], current_length: size, source: u8[]) -> i32
proc io_buffer_copy(destination: u8[], source: u8[], count: u64, allow_overlap: Bool) -> Bool
proc io_buffer_clear(data: u8[], length: *size) -> Bool
proc io_buffer_consume(data: u8[], length: *size, count: size) -> Bool
proc io_buffer_capacity(data: u8[]) -> size
```

### `io/buffered_reader.vitl`

```vitte
proc io_buffered_reader_read_byte(descriptor: i32, buffer: u8[], position: *u64, available: *u64) -> i32
proc io_buffered_reader_peek_byte(descriptor: i32, buffer: u8[], position: *u64, available: *u64) -> i32
proc io_buffered_reader_read(descriptor: i32, buffer: u8[], position: *u64, available: *u64, destination: u8[]) -> i64
proc io_buffered_reader_read_line(descriptor: i32, buffer: u8[], position: *u64, available: *u64, destination: u8[], count: *u64) -> i32
proc io_buffered_reader_reset(position: *u64, available: *u64) -> Bool
```

### `io/buffered_writer.vitl`

```vitte
proc io_buffered_writer_write(descriptor: i32, buffer: u8[], length: *u64, source: u8[]) -> i64
proc io_buffered_writer_flush(descriptor: i32, buffer: u8[], length: *u64) -> i32
```

### `io/console.vitl`

```vitte
proc io_console_is_interactive() -> Bool
proc io_console_read_line(destination: u8[], count: *u64) -> i32
proc io_console_write(value: String) -> i64
proc io_console_error(value: String) -> i64
```

### `io/descriptor.vitl`

```vitte
extern proc vitte_io_read(descriptor: i32, buffer: *u8, length: u64) -> i64
extern proc vitte_io_write(descriptor: i32, buffer: *const u8, length: u64) -> i64
extern proc vitte_io_write_all(descriptor: i32, buffer: *const u8, length: u64) -> i64
extern proc vitte_io_write_string(descriptor: i32, value: String) -> i64
extern proc vitte_io_write_byte(descriptor: i32, value: u8) -> i64
extern proc vitte_io_write_char(descriptor: i32, value: u32) -> i64
extern proc vitte_io_read_byte(descriptor: i32) -> i32
extern proc vitte_io_read_char(descriptor: i32) -> i32
extern proc vitte_io_read_exact(descriptor: i32, buffer: *u8, length: u64) -> i32
extern proc vitte_io_read_line(descriptor: i32, buffer: *u8, capacity: u64, read_count: *u64) -> i32
extern proc vitte_io_read_until(descriptor: i32, buffer: *u8, capacity: u64, delimiter: u8, read_count: *u64) -> i32
extern proc vitte_io_read_all(descriptor: i32, buffer: *u8, capacity: u64, read_count: *u64) -> i32
extern proc vitte_io_flush(descriptor: i32) -> Bool
extern proc vitte_io_close(descriptor: i32) -> Bool
extern proc vitte_io_duplicate(descriptor: i32) -> i32
extern proc vitte_io_pipe(read_descriptor: *i32, write_descriptor: *i32) -> Bool
extern proc vitte_io_open_read(path: String) -> i32
extern proc vitte_io_open_write(path: String) -> i32
extern proc vitte_io_open_append(path: String) -> i32
extern proc vitte_io_seek(descriptor: i32, distance: i64, origin: i32) -> i64
extern proc vitte_io_tell(descriptor: i32) -> i64
extern proc vitte_io_is_terminal(descriptor: i32) -> Bool
extern proc vitte_io_terminal_size(descriptor: i32, rows: *u64, columns: *u64) -> Bool
extern proc vitte_io_ansi_supported(descriptor: i32) -> Bool
extern proc vitte_io_terminal_clear(descriptor: i32) -> Bool
extern proc vitte_io_terminal_cursor(descriptor: i32, row: u32, column: u32) -> Bool
extern proc vitte_io_terminal_color(descriptor: i32, foreground: i32, background: i32, bold: Bool) -> Bool
extern proc vitte_io_terminal_reset(descriptor: i32) -> Bool
extern proc vitte_io_read_slice(descriptor: i32, buffer: u8[]) -> i64
extern proc vitte_io_write_slice(descriptor: i32, buffer: u8[]) -> i64
extern proc vitte_io_write_all_slice(descriptor: i32, buffer: u8[]) -> i64
extern proc vitte_io_read_exact_slice(descriptor: i32, buffer: u8[], read_count: *u64) -> i32
extern proc vitte_io_read_line_slice(descriptor: i32, buffer: u8[], read_count: *u64) -> i32
extern proc vitte_io_read_until_slice(descriptor: i32, buffer: u8[], delimiter: u8, read_count: *u64) -> i32
extern proc vitte_io_read_all_slice(descriptor: i32, buffer: u8[], read_count: *u64) -> i32
extern proc vitte_io_buffered_read_byte_slice(descriptor: i32, buffer: u8[], position: *u64, available: *u64) -> i32
extern proc vitte_io_buffered_peek_byte_slice(descriptor: i32, buffer: u8[], position: *u64, available: *u64) -> i32
extern proc vitte_io_buffered_read_slice(descriptor: i32, buffer: u8[], position: *u64, available: *u64, destination: u8[]) -> i64
extern proc vitte_io_buffered_read_line_slice(descriptor: i32, buffer: u8[], position: *u64, available: *u64, destination: u8[], read_count: *u64) -> i32
extern proc vitte_io_buffered_write_slice(descriptor: i32, buffer: u8[], length: *u64, data: u8[]) -> i64
extern proc vitte_io_buffered_flush_slice(descriptor: i32, buffer: u8[], length: *u64) -> i32
extern proc vitte_io_copy_slice(destination: u8[], source: u8[], count: u64, allow_overlap: Bool) -> Bool
extern proc vitte_io_buffer_append_slice(destination: u8[], current_length: size, source: u8[]) -> i32
proc io_read(descriptor: i32, buffer: *u8, length: u64) -> i64
proc io_write(descriptor: i32, buffer: *const u8, length: u64) -> i64
proc io_write_all(descriptor: i32, buffer: *const u8, length: u64) -> i64
proc io_read_bytes(descriptor: i32, buffer: u8[]) -> i64
proc io_write_bytes(descriptor: i32, buffer: u8[]) -> i64
proc io_write_all_bytes(descriptor: i32, buffer: u8[]) -> i64
proc io_close(descriptor: i32) -> Bool
proc io_duplicate(descriptor: i32) -> i32
proc io_open_read(path: String) -> i32
proc io_open_write(path: String) -> i32
proc io_open_append(path: String) -> i32
```

### `io/endian.vitl`

```vitte
extern proc vitte_io_is_little_endian() -> Bool
const IO_LITTLE_ENDIAN: Bool = true
const IO_BIG_ENDIAN: Bool = false
proc io_native_is_little_endian() -> Bool
```

### `io/error.vitl`

```vitte
const IO_OK: i32 = 0
const IO_EOF: i32 = 1
const IO_TRUNCATED: i32 = 2
const IO_INVALID: i32 = -2
const IO_ERROR: i32 = -1
const IO_BYTE_EOF: i32 = -1
const IO_BYTE_ERROR: i32 = -2
proc io_last_error() -> i32
extern proc vitte_io_last_error() -> i32
```

### `io/format.vitl`

```vitte
extern proc vitte_io_format_i32(value: i32, buffer: *u8, capacity: u64) -> i64
extern proc vitte_io_format_i64(value: i64, buffer: *u8, capacity: u64) -> i64
extern proc vitte_io_format_u64(value: u64, buffer: *u8, capacity: u64) -> i64
extern proc vitte_io_format_hex_u64(value: u64, buffer: *u8, capacity: u64) -> i64
extern proc vitte_io_format_u64_base(value: u64, base: u32, buffer: *u8, capacity: u64) -> i64
extern proc vitte_io_format_f64(value: f64, precision: i32, buffer: *u8, capacity: u64) -> i64
extern proc vitte_io_format_f64_scientific(value: f64, precision: i32, buffer: *u8, capacity: u64) -> i64
extern proc vitte_io_write_formatted(descriptor: i32, buffer: *const u8, length: i64) -> i64
proc io_format_i32(value: i32, buffer: *u8, capacity: u64) -> i64
proc io_format_i64(value: i64, buffer: *u8, capacity: u64) -> i64
proc io_format_u64(value: u64, buffer: *u8, capacity: u64) -> i64
proc io_format_hex_u64(value: u64, buffer: *u8, capacity: u64) -> i64
proc io_format_base_u64(value: u64, base: u32, buffer: *u8, capacity: u64) -> i64
proc io_format_f64(value: f64, precision: i32, buffer: *u8, capacity: u64) -> i64
proc io_format_f64_scientific(value: f64, precision: i32, buffer: *u8, capacity: u64) -> i64
proc io_write_i32(descriptor: i32, value: i32, scratch: *u8, capacity: u64) -> i64
proc io_print_i32(value: i32, scratch: *u8, capacity: u64) -> i64
proc io_print_i64(value: i64, scratch: *u8, capacity: u64) -> i64
proc io_print_u64(value: u64, scratch: *u8, capacity: u64) -> i64
```

### `io/input.vitl`

```vitte
proc io_stdin_read(destination: u8[]) -> i64
proc io_stdin_read_exact(destination: u8[], count: *u64) -> i32
proc io_stdin_read_line(destination: u8[], count: *u64) -> i32
proc io_stdin_read_until(destination: u8[], delimiter: u8, count: *u64) -> i32
proc io_stdin_read_byte() -> i32
proc io_stdin_read_char() -> i32
```

### `io/output.vitl`

```vitte
proc io_print(value: String) -> i64
proc io_println(value: String) -> i64
proc io_eprint(value: String) -> i64
proc io_eprintln(value: String) -> i64
proc write(value: String)
proc write_line(value: String)
proc io_stdout_flush() -> Bool
proc io_stderr_flush() -> Bool
```

### `io/pipe.vitl`

```vitte
proc io_pipe_create(read_descriptor: *i32, write_descriptor: *i32) -> Bool
proc io_pipe_read(descriptor: i32, destination: u8[]) -> i64
proc io_pipe_write(descriptor: i32, source: u8[]) -> i64
proc io_pipe_close(descriptor: i32) -> Bool
```

### `io/reader.vitl`

```vitte
proc io_reader_read(descriptor: i32, destination: u8[]) -> i64
proc io_reader_read_exact(descriptor: i32, destination: u8[], count: *u64) -> i32
proc io_reader_read_line(descriptor: i32, destination: u8[], count: *u64) -> i32
proc io_reader_read_until(descriptor: i32, destination: u8[], delimiter: u8, count: *u64) -> i32
proc io_reader_read_all(descriptor: i32, destination: u8[], count: *u64) -> i32
proc io_reader_read_byte(descriptor: i32) -> i32
proc io_reader_read_char(descriptor: i32) -> i32
```

### `io/scanner.vitl`

```vitte
extern proc vitte_io_parse_i32(input: String, output: *i32) -> Bool
extern proc vitte_io_parse_i64(input: String, output: *i64) -> Bool
extern proc vitte_io_parse_u32(input: String, output: *u32) -> Bool
extern proc vitte_io_parse_u64(input: String, output: *u64) -> Bool
extern proc vitte_io_parse_f64(input: String, output: *f64) -> Bool
extern proc vitte_io_parse_bool(input: String, output: *Bool) -> Bool
proc io_scan_i32(input: String, output: *i32) -> Bool
proc io_scan_i64(input: String, output: *i64) -> Bool
proc io_scan_u32(input: String, output: *u32) -> Bool
proc io_scan_u64(input: String, output: *u64) -> Bool
proc io_scan_f64(input: String, output: *f64) -> Bool
proc io_scan_bool(input: String, output: *Bool) -> Bool
```

### `io/seek.vitl`

```vitte
proc io_seek_start(descriptor: i32, distance: i64) -> i64
proc io_seek_current(descriptor: i32, distance: i64) -> i64
proc io_seek_end(descriptor: i32, distance: i64) -> i64
proc io_rewind(descriptor: i32) -> i64
proc io_skip(descriptor: i32, distance: i64) -> i64
```

### `io/standard.vitl`

```vitte
const IO_STDIN: i32 = 0
const IO_STDOUT: i32 = 1
const IO_STDERR: i32 = 2
```

### `io/stream.vitl`

```vitte
const IO_SEEK_START: i32 = 0
const IO_SEEK_CURRENT: i32 = 1
const IO_SEEK_END: i32 = 2
proc io_stream_seek(descriptor: i32, distance: i64, origin: i32) -> i64
proc io_stream_tell(descriptor: i32) -> i64
proc io_stream_flush(descriptor: i32) -> Bool
proc io_stream_close(descriptor: i32) -> Bool
```

### `io/terminal.vitl`

```vitte
proc io_terminal_is_tty(descriptor: i32) -> Bool
proc io_terminal_size(descriptor: i32, rows: *u64, columns: *u64) -> Bool
proc io_terminal_supports_ansi(descriptor: i32) -> Bool
proc io_terminal_clear(descriptor: i32) -> Bool
proc io_terminal_cursor(descriptor: i32, row: u32, column: u32) -> Bool
proc io_terminal_color(descriptor: i32, foreground: i32, background: i32, bold: Bool) -> Bool
proc io_terminal_reset(descriptor: i32) -> Bool
```

### `io/text.vitl`

```vitte
extern proc vitte_io_validate_utf8_slice(text: u8[]) -> Bool
extern proc vitte_io_is_ascii_slice(text: u8[]) -> Bool
proc io_text_is_valid_utf8(text: u8[]) -> Bool
proc io_text_is_ascii(text: u8[]) -> Bool
proc io_text_has_utf8_bom(text: u8[]) -> Bool
```

### `io/writer.vitl`

```vitte
proc io_writer_write_bytes(descriptor: i32, source: u8[]) -> i64
proc io_writer_write_all_bytes(descriptor: i32, source: u8[]) -> i64
proc io_writer_write_string(descriptor: i32, source: String) -> i64
proc io_writer_write_byte(descriptor: i32, value: u8) -> i64
proc io_writer_write_char(descriptor: i32, value: u32) -> i64
proc io_writer_flush(descriptor: i32) -> Bool
```

### `math/algebra.vitl`

```vitte
extern proc sqrt(value: f64) -> f64
extern proc pow(base: f64, exponent: f64) -> f64
proc square_root_f64(value: f64) -> f64
proc power_f64(base: f64, exponent: f64) -> f64
```

### `math/arithmetic.vitl`

```vitte
extern proc fabs(value: f64) -> f64
extern proc floor(value: f64) -> f64
extern proc ceil(value: f64) -> f64
proc absolute_f64(value: f64) -> f64
proc floor_f64(value: f64) -> f64
proc ceil_f64(value: f64) -> f64
proc min_i32(left: i32, right: i32) -> i32
proc max_i32(left: i32, right: i32) -> i32
```

### `math/exponential.vitl`

```vitte
extern proc exp(value: f64) -> f64
proc exponential_f64(value: f64) -> f64
```

### `math/logarithm.vitl`

```vitte
extern proc log(value: f64) -> f64
proc logarithm_f64(value: f64) -> f64
```

### `math/trigonometry.vitl`

```vitte
extern proc sin(value: f64) -> f64
extern proc cos(value: f64) -> f64
proc sine_f64(value: f64) -> f64
proc cosine_f64(value: f64) -> f64
```

### `mem/mem.vitl`

```vitte
proc zero_i32_4() -> i32[4]
proc copy_i32_4(values: i32[4]) -> i32[4]
```

### `os/os.vitl`

```vitte
extern proc vitte_os_process_id() -> u64
extern proc vitte_os_environment_exists(name: String) -> Bool
extern proc vitte_os_exit(status: i32)
proc process_id() -> u64
proc environment_exists(name: String) -> Bool
proc exit(status: i32)
```

### `string/string.vitl`

```vitte
extern proc vitte_string_length(value: String) -> u64
extern proc vitte_string_starts_with(value: String, prefix: String) -> Bool
extern proc vitte_string_contains(value: String, needle: String) -> Bool
proc equals(left: String, right: String) -> Bool
proc is_empty(value: String) -> Bool
proc length(value: String) -> u64
proc starts_with(value: String, prefix: String) -> Bool
proc contains(value: String, needle: String) -> Bool
```

### `time/time.vitl`

```vitte
extern proc vitte_time_unix_seconds() -> i64
extern proc vitte_time_unix_milliseconds() -> i64
proc unix_seconds() -> i64
proc unix_milliseconds() -> i64
```
