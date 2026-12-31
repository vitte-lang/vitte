# Système de types Vitte — état vérifié

Ce document décrit l’implémentation présente dans le dépôt. Il ne présente pas
les fonctionnalités visées mais absentes comme si elles étaient déjà prises en
charge. La grammaire reste celle de `syntax/grammar.ebnf`. LLVM est le seul backend de génération native; ses limitations ne changent pas les règles du langage.

## Types primitifs

Les tailles et alignements ci-dessous sont ceux que le compilateur initialise
pour le modèle 64 bits utilisé par le backend hôte validé. La taille des pointeurs dépend du DataLayout LLVM de la cible. `size` et `uintptr` sont donc actuellement des entiers
non signés de 64 bits; `int` et `uint` sont des entiers fixes de 32 bits.

| Type | Taille / alignement | Valeurs ou représentation | Type LLVM lorsque abaissé | Notes |
| --- | ---: | --- | --- | --- |
| `Bool` | 1 / 1 | faux ou vrai | `i1` | Le stockage en mémoire suit le layout cible. |
| `i8`, `u8` | 1 / 1 | entiers sur 8 bits | `i8` | Les opérations signées et non signées restent distinctes sémantiquement. |
| `i16`, `u16` | 2 / 2 | entiers sur 16 bits | `i16` | Largeur vérifiée à l’abaissement. |
| `i32`, `u32`, `int`, `uint`, `rune` | 4 / 4 | entiers sur 32 bits | `i32` | `rune` occupe 32 bits mais n’est pas classé comme entier numérique. |
| `i64`, `u64`, `f64` | 8 / 8 | entier signé, entier non signé, IEEE 754 binary64 | `i64`, `double` | Alignement effectif fourni par le DataLayout LLVM. |
| `f32` | 4 / 4 | IEEE 754 binary32 | `float` | Les opérations et constantes utilisent le type flottant interne. |
| `size`, `uintptr`, pointeur | cible | entier non signé ou adresse | entier de largeur pointeur / `ptr` | Les valeurs pointeur ne sont pas encore abaissées de façon générale. |
| `String` | 3 champs | pointeur, longueur, capacité | `{ ptr, i64, i64 }` on the validated 64-bit host | Lowering limité; compatibilité ABI C générale non garantie. |
| `Unit` | 0 / 0 | absence de valeur | `void` | Équivalent interne de `void`. |

Les tailles des types scalaires correspondent à leurs largeurs binaires. Les
constantes entières flexibles sont vérifiées avant leur abaissement vers un type
fixe. `package/core/limits.vitl` fournit maintenant les bornes de `i8`, `i16`,
`i32`, `i64`, `u8`, `u16`, `u32`, `u64`, `int` et `uint`, ainsi que les
constantes flottantes déjà exposées. Les anciens noms `I32_MIN`, `U64_MAX`, etc.
sont conservés.

La constante `LIMIT_F64_MIN_SUBNORMAL` est construite à partir de la plus petite
valeur normale et de l’epsilon binary64. Le lexer rejette un littéral décimal
direct qui s’arrondit en subnormal avec `ERANGE`; l’expression évite cette
limitation tout en conservant la constante publique.

Vitte ne définit pas de primitives `isize` ou `usize`. `size` est non signé et
de largeur pointeur; `uintptr` sert à représenter les adresses. `int` ne doit
pas être utilisé comme synonyme de `isize`: il reste 32 bits. Il n’existe pas
de type `Char` séparé. `rune` est un type 32 bits distinct, mais le compilateur
ne garantit pas à lui seul que chaque valeur stockée soit un scalaire Unicode
valide.

Les types ne reçoivent pas de valeur par défaut implicite. Une déclaration
modifiable peut rester sans initialiseur selon la forme existante, mais lire
une valeur non initialisée n’est pas une valeur par défaut définie par le
langage.

## Sortie textuelle intégrée

Les instructions existantes `printn` et `println` acceptent les chaînes,
booléens, `rune`, entiers signés/non signés intégrés, `size`,
`uintptr`, `f32` et `f64`. Elles ne proposent pas d’affichage automatique des
tableaux, pointeurs ou structures. `printn` n’ajoute rien; `println` ajoute
exactement un octet LF. Les runes sont encodées
en UTF-8; le helper runtime refuse les scalaires Unicode invalides avec `EILSEQ`,
mais l’instruction intégrée ne transmet pas ce statut au programme. Les flottants
sont formatés par `%g` selon la locale C active. Les écritures vérifiables
restent disponibles via les fonctions IO qui retournent un compte d’octets ou
un statut. Les procédures `print`, `eprint` et `eprintln` du package IO
acceptent `String`; elles n’ajoutent aucun mot-clé au langage.

Les plages entières sont les plages usuelles : `iN` va de `-2^(N-1)` à
`2^(N-1)-1`; `uN` va de `0` à `2^N-1`. `int`/`uint` suivent `i32`/`u32`.
Sur les trois cibles reconnues, `size` et `uintptr` ont 64 bits. `f32` et `f64`
utilisent les formats IEEE 754 binary32 et binary64. La bibliothèque expose le
maximum fini et le minimum normal, mais pas de constantes nommées pour NaN,
l’infini ou les valeurs subnormales.

## Littéraux et inférence

- Les entiers acceptent désormais les formes décimales, binaires (`0b`/`0B`),
  octales (`0o`/`0O`) et hexadécimales (`0x`/`0X`). Les chiffres invalides,
  préfixes vides, suffixes et dépassements de `uintmax_t` sont rejetés par le
  lexer. Les séparateurs `_` ne sont pas pris en charge.
- Les flottants décimaux acceptent une partie fractionnaire (`1.5`) et un
  exposant (`1.5e10`, `2e3`). Une valeur hors plage signalée par `strtod` est
  rejetée. Les flottants hexadécimaux ne sont pas pris en charge.
- Un entier décimal qui tient dans `i32` est d’abord flexible puis abaissé en
  `i32`; sinon il devient `i64` s’il tient, et une valeur positive plus grande
  est représentée comme `u64`. Un entier au-delà de `u64` est rejeté.
- Le littéral négatif `-9223372036854775808` est reconnu comme `i64` minimum,
  même si sa magnitude positive ne tient pas dans un `i64`.
- Un flottant non annoté devient `f64`. Les constantes entières flexibles sont
  promues vers un type entier cible uniquement si le signe et la plage
  conviennent. Un entier signé n’est pas implicitement converti en non signé,
  ni l’inverse. Les types entiers fixes s’élargissent implicitement seulement
  vers un type de même signe au moins aussi large. `f32` s’élargit vers `f64`.
- Les variables locales, globales et constantes initialisées infèrent leur
  type de l’expression lorsque le contexte le permet. Les tableaux littéraux
  infèrent leur élément et leur longueur; un tableau vide doit avoir un contexte
  de type. Les procédures sans type de retour déclaré renvoient `Unit`.

Le compilateur n’expose pas de syntaxe d’expression de conversion explicite:
`as` est réservé mais n’est pas analysé comme opérateur, et `i64(value)` n’est
pas une conversion de type. Des conversions internes servent à l’abaissement
des types compatibles, mais ne constituent pas une API source. Les conversions
texte (`String` vers/depuis nombres ou booléens) ne sont pas fournies comme
ensemble générique dans `package/core/`.

## Compatibilité des opérations

Les opérations arithmétiques acceptent des opérandes numériques après
l’unification de leurs types par le vérificateur. Les signes différents ne
sont pas convertis implicitement. Les comparaisons numériques renvoient
`Bool`; l’égalité existe également pour les chaînes et certains types
compatibles. `and`, `or`, `not` sont booléens. Les opérateurs binaires et de
décalage ne font pas partie de la grammaire source actuelle, même si des cases
internes de l’évaluateur subsistent.

La division entière par zéro et le cas signé minimum divisé par `-1` sont
diagnostiqués lors de l’évaluation constante. Le lexer rejette les littéraux
hors plage. Le comportement complet des dépassements arithmétiques à l’exécution
n’est pas défini par une vérification de débordement systématique; le code
généré ne doit pas être considéré comme un mode arithmétique avec trap garanti.
Les règles des décalages invalides ne sont pas pertinentes tant que leur
syntaxe n’est pas exposée.

Les diagnostics indiquent le fichier, la ligne et la colonne et incluent la
cause dans le texte. Les types attendu et obtenu ne sont pas systématiquement
présentés ensemble. Il n’existe pas encore de codes d’erreur stables distincts
des messages.

## Tableaux, structures, génériques et pointeurs

- Les tableaux de taille fixe acceptent les types compatibles et les dimensions
  imbriquées existantes. Les longueurs sont évaluées à la compilation. `T[]`
  utilise la représentation interne de slice (pointeur, longueur, capacité).
  Les accès dynamiques aux tableaux fixes vérifient les bornes dans le runtime.
- Les tailles de tableaux, les décalages de champs, le padding des structures,
  unions, tuples et unions taguées vérifient maintenant les additions,
  alignements et multiplications contre `SIZE_MAX`. Une longueur fixe qui
  entrerait en collision avec le marqueur interne `SIZE_UNDEFINED` est rejetée.
- Les structures génériques existantes ont un seul paramètre de type. Les
  structures et tableaux fixes existent dans le modèle de types, mais leur
  lowering LLVM complet et leur passage ABI ne sont pas implémentés.
- Les procédures génériques, les paramètres génériques constants, plusieurs
  paramètres de type, l’inférence générique explicite et la monomorphisation
  des procédures ne sont pas implémentés. Il ne faut pas contourner ces limites
  par des spécialisations prétendument génériques.
- Les formes de pointeur portent les qualifications de nullabilité et de
  lecture seule. La compatibilité préserve ces garanties; l’indexation ou le
  déréférencement d’un pointeur nullable est rejeté. Les déréférencements et
  indexations de pointeurs non nuls reçoivent aussi un contrôle runtime contre
  l’adresse nulle.
- `pointer[index]` accepte désormais les pointeurs vers un type complet de
  taille non nulle. L’index est exprimé en éléments. Les index signés négatifs,
  le débordement de multiplication et le retour d’adresse par wraparound sont
  arrêtés à l’exécution. Un pointeur brut ne portant pas de longueur, aucune
  vérification de borne de l’allocation n’est possible. L’écriture via
  `*const T` est rejetée. La sécurité mémoire globale n’est pas prouvée.

## Backend et ABI

Le backend LLVM utilise les types entiers de largeur exacte, `float`, `double`,
`ptr` et un agrégat à trois champs pour les chaînes. Cette représentation ne
constitue pas encore une ABI C générale. Les agrégats, pointeurs, variables
globales et plusieurs fonctions du runtime restent hors du lowering complet.

La matrice de cibles LLVM sépare la présence d’un backend de la génération
d’objet, du linker, du runtime et de l’exécution. Dans ce checkout, seul le
chemin hôte macOS ARM64 est validé de bout en bout pour le sous-ensemble scalaire
et le contrôle de flux ordinaire.

## Vérifications réalisées dans cette révision

- Reconstruction du compilateur C, du runtime C et du binaire de test mémoire
  avec les avertissements stricts du projet.
- Vérification sémantique de `memory.vitl`, `pointer.vitl`, `allocator.vitl`,
  `arena.vitl` et `pool.vitl` réussie.
- Tests C du runtime mémoire réussis sur macOS arm64 et Debian trixie Linux
  arm64. Ils couvrent les statuts, les tailles nulles, les débordements,
  l’injection d’échec, la conservation de realloc, l’alignement, les
  chevauchements, les comparaisons, la recherche et la permutation.
- Le harnais scalaire et de contrôle de flux compilé par LLVM a passé. Le baseline comparatif et les valeurs attendues sont documentés dans `tests/llvm/reference-baseline.md`. Les programmes mémoire complets restent bloqués par le lowering LLVM des pointeurs et agrégats.
- Les procédures `numeric_i32_next_prime`, `numeric_i64_next_prime` et
  `arithmetic_next_prime_i32` avaient un `return` inatteignable après une boucle
  infinie; ces retours ont été supprimés. Les conversions d’entiers vers `f64`
  passent maintenant par les procédures dédiées de `core/conversion`.
- La validation isolée `tests/core/run` passe pour les 24 modules core et les
  exemples compilés/exécutés. `make check` échoue encore dans des suites qui
  chargent `package/io/binary.vitl`: cette source affecte implicitement des
  valeurs `u64`/`i64` à des types plus étroits ou de signe différent, conversions
  que le système de types interdit. Le reste de la suite n’est donc pas annoncé
  comme validé globalement.
- Les essais natifs end-to-end ne couvrent que Darwin arm64. Le test runtime C
  Debian arm64 ne valide pas le compilateur LLVM ou son ABI dans ce conteneur.

## Limites à traiter

Les conversions explicites source, les conversions textuelles robustes, les
procédures et génériques constants, les diagnostics à codes stables, une
politique complète de dépassement entier, des propriétés de réflexion de type,
les valeurs NaN/infinies comme constantes nommées, les cibles 32 bits et la
validation ABI exhaustive restent à concevoir et tester. Les littéraux flottants
vers `f32` peuvent être arrondis par l’abaissement; la politique de perte de
précision n’est pas encore formalisée. Les vérifications runtime des pointeurs
ne détectent pas un pointeur non nul invalide, libéré ou hors de son allocation.
Aucune compatibilité multi-architecture ou ABI non testée n’est affirmée ici.
