# Audit final du dépôt Vitte

Date de l’audit : 16 décembre 2026  
Périmètre : instantané local `/Users/vincent/Documents/harec-0.26.0`.

## Mise à jour après correction d’AUD-001

Le défaut flottant décrit ci-dessous a été corrigé dans `src/check.c` : un
littéral `STORAGE_FCONST` conserve sa valeur dans l’expression et reçoit des
bornes neutres dans le type flexible, au lieu de convertir sa valeur `double`
en `int64_t`. `tests/vitte/floating_limits.vit` couvre les limites normales
`f32`/`f64` ainsi que l’inférence flottante.

Le target `make check` ajoute désormais `halt_on_error=1` à `UBSAN_OPTIONS` pour
ses runners, y compris les suites natives et standard-library. Après correction,
`make clean && make PLATFORM=macos ARCH=aarch64 CC=clang check` passe, et le
build ASan/UBSan strict passe aussi avec `UBSAN_OPTIONS=halt_on_error=1` sur
macOS Apple Silicon, y compris la reproduction historique :
`VITTE_ROOT="$PWD" .bin/vitte check package/core/limits.vitl`. L’option
`ASAN_OPTIONS=detect_leaks=1` n’est pas prise en charge par le runtime sanitizer
de cette machine; la passe validée utilise ASan sans LSan.

AUD-001 est donc **corrigé et vérifié sur l’hôte disponible**. Les autres
risques du rapport, notamment l’absence de validation native multiplateforme,
la traçabilité Git et la revue des licences, restent ouverts; le verdict de
préparation à publication ne change pas. Les vérifications fonctionnelles et
la passe ASan/UBSan stricte passent sur macOS Apple Silicon; LeakSanitizer
(LSan) n’est pas pris en charge par le runtime sanitizer de cet hôte et n’est
pas revendiqué.

Après l’audit initial, l’installateur a également été testé de bout en bout
sur cet hôte : `installer/tests/run.sh --integration` passe ses 13 contrôles,
dont le build et `make check`, les neuf exemples `.vitl`, une installation et
une réinstallation dans un préfixe temporaire avec espaces, la vérification
du manifeste et la désinstallation sûre. Ces résultats ne constituent pas une
validation multiplateforme. La suite rapide passe 10 contrôles. `pwsh` et
ShellCheck ne sont pas installés ici; les scripts PowerShell et l’analyse
ShellCheck n’ont donc pas été exécutés.

> Cet audit concerne le contenu présent dans cet espace de travail. Le dossier
> ne contient pas de métadonnées Git (`git rev-parse` échoue), donc le commit,
> les fichiers réellement suivis, les sous-modules et l’état du dépôt distant
> n’ont pas pu être établis. Le nom du dossier est encore `harec-0.26.0`, alors
> que le README présente Vitte Core et que la demande désigne `vitte-minimal`.
> Cette note décrit la rédaction initiale de l’audit. Une correction
> postérieure d’AUD-001 a modifié le compilateur, ses fixtures/tests et la
> configuration de vérification; elle est documentée dans la mise à jour
> ci-dessus. L’absence de métadonnées Git empêche toujours d’établir l’état
> exact des fichiers suivis et du dépôt distant.

## Résumé exécutif

Le compilateur se construit proprement en C11 sur l’hôte macOS Apple Silicon,
et les tests de syntaxe, de sémantique, de CLI, de QBE, d’édition de liens et
d’exécution native passent sur cet hôte. L’installation dans un préfixe
temporaire a aussi été utilisée pour vérifier une compilation et une exécution
avec la bibliothèque standard installée.

La passe de vérification indéfinie initiale a révélé un défaut reproductible
sur `CORE_F32_MAX` : `src/check.c` convertissait sa valeur `double` hors plage
en `int64_t` pour créer un type flottant flexible. Ce défaut a été corrigé et
la suite sanitizer est maintenant configurée pour s’arrêter à tout diagnostic
UBSan; voir la mise à jour en tête de ce rapport.

Le projet reste **utilisable expérimentalement**, mais il n’est pas prêt pour
une publication officielle. AUD-001 est résolu sur macOS ARM64; l’absence de
validation native hors de cet hôte, la traçabilité incertaine des fichiers
ignorés par Git dans cet instantané, des dépendances CI non épinglées, ainsi
que les incohérences de documentation et de périmètre de licence restent à
traiter.

## Inventaire

| Composant | Présence dans l’instantané |
| --- | ---: |
| Sources C sous `src/` | 20 fichiers, environ 17 132 lignes avec les en-têtes |
| En-têtes sous `include/` | 16 fichiers |
| Runtime C/H sous `rt/` | 1 implémentation et 1 interface, plus `README` et `COPYING` |
| Bibliothèque `.vitl` | 19 fichiers |
| Exemples autonomes `.vit` | 9 fichiers |
| Fichiers sous `tests/` | 143, en comptant les scripts et fixtures |
| Grammaire et mots-clés | `syntax/grammar.ebnf`, `syntax/keywords.txt` |
| Configuration système et CI | 6 configurations locales, 4 manifests SourceHut |
| Documentation | `README.md`, `STDLIB.md`, `rt/README`, `docs/platforms.md` |

L’architecture est celle d’un compilateur C modulaire : lexer (`lex.c`), parser
et AST (`parse.c`, `ast.c`), vérification/résolution (`check.c`, `scope.c`,
`mod.c`, `type_store.c`, `types.c`), évaluation constante (`eval.c`), génération
et émission QBE (`gen.c`, `qbe.c`, `qinstr.c`, `qtype.c`, `emit.c`), CLI
(`main.c`), puis driver shell, runtime C et bibliothèque `.vitl`.

QBE est le backend de génération vérifié ici. Aucun LLVM ni machine virtuelle
n’est présent dans la chaîne observée. Le runtime expose des opérations
d’hôte en C; les modules standard composent les capacités disponibles en
Vitte.

Le manifeste `.gitmodules` est absent. L’absence de `.git` empêche cependant
de vérifier le statut de suivi des fichiers et l’historique de leurs licences.

## Compilation et tests réellement exécutés

### Reconstruction propre et suite normale

Commande exécutée depuis le dépôt :

```sh
make clean && make PLATFORM=macos ARCH=aarch64 CC=clang check
```

Résultat : code de sortie `0`. La compilation a utilisé C11, `-Wall -Wextra
-Werror -pedantic` (avec l’exception configurée pour les paramètres inutilisés)
et Apple Clang 21.0.4.1. La suite a affiché les réussites suivantes :

- runtime C;
- lexer;
- parser;
- analyse sémantique;
- compilateur et fixtures positives/négatives;
- CLI;
- génération QBE, édition de liens et exécution native;
- neuf exemples de bibliothèque standard.

Le runner parser parcourt 18 fixtures négatives dans `tests/parser/negative/`.
Les suites Vitte contiennent 22 sources `.vit` positives à la racine de
`tests/vitte/`, 73 fixtures dans `tests/vitte/negative/` et 8 cas sémantiques
explicitement nommés `semantic_*.vit`. Les catégories se recouvrent entre
runners; le projet ne publie pas de compteur agrégé d’assertions exécutées.
Les 22 programmes du runner natif ont été compilés, liés et exécutés avec
comparaison de leurs sorties attendues. Les tests incluent des appels externes
C, une structure passée par ABI C, des pointeurs génériques imbriqués et un
échec de bornes de tableau attendu.

### Sanitizers

Commande de vérification instrumentée :

```sh
make clean && make PLATFORM=macos ARCH=aarch64 CC=clang \
  CFLAGS='-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -std=c11 -D_XOPEN_SOURCE=700 -Iinclude -Wall -Wextra -Werror -pedantic -Wno-unused-parameter' \
  LDFLAGS='-fsanitize=address,undefined' check
```

Lors de l’audit initial, avant la correction décrite en tête du rapport, la
commande terminait par le code `0` tout en laissant UBSan signaler
`src/check.c:1322` avec `3.40282e+38 is outside the range of representable
values of type 'long long'`. Le mode normal d’UBSan récupérait alors après le
signal. Le cas qui reproduisait le défaut était :

```sh
UBSAN_OPTIONS=halt_on_error=1 VITTE_ROOT="$PWD" \
  .bin/vitte check package/core/limits.vitl
```

Avant la correction, cette commande terminait avec le code `134` et signalait
le littéral `3.402823466e38` de `package/core/limits.vitl:9`. Elle passe maintenant
dans le build ASan/UBSan strict. LSan n’est pas pris en charge sur cet hôte;
son absence ne prouve pas l’absence de fuites. Les suites testées ne couvrent
pas toutes les entrées, et le runtime lié aux exécutables natifs n’est pas
recompilé avec les mêmes options par le driver.

### Installation

`make install` a été exécuté avec un `PREFIX` et un `BINDIR` sous un répertoire
temporaire. Le `vittec` installé a affiché `vittec 0.1.0-alpha`; le driver
installé a vérifié puis exécuté `examples/stdlib/core_example.vit` en important
la bibliothèque installée. Sortie observée : `core-ok`.

Depuis l’audit initial, `installer/tests/run.sh --integration` a également
vérifié l’installation, la réinstallation et la désinstallation sûres sous un
préfixe temporaire. La cible historique `make uninstall` n’a pas été exécutée;
seul `make -n uninstall` a été inspecté. Le Makefile retire les fichiers mais
peut laisser les répertoires vides. Voir AUD-009 pour cette limite précise.

### Cibles QBE

Pour un même fichier IR produit depuis `tests/vitte/native.vit`, le QBE local a
généré de l’assembleur pour `amd64_sysv`, `amd64_apple`, `amd64_win`, `arm64`,
`arm64_apple` et `rv64`. La demande de cible `i386` a échoué avec
`unknown target 'i386'`.

Cette vérification valide uniquement l’émission assembleur QBE à partir de cet
IR. Elle ne valide ni le compilateur croisé, ni l’assembleur système, ni le
runtime, ni l’éditeur de liens de ces plateformes.

## État fonctionnel du langage

La grammaire actuelle se présente explicitement comme le sous-ensemble implémenté,
pas comme une spécification complète de toutes les fonctionnalités futures de
Vitte. Les lignes ci-dessous décrivent ce qui est couvert par le code et les
tests présents.

| Fonctionnalité | État vérifié | Limite principale |
| --- | --- | --- |
| Lexer, chaînes, échappements, commentaires, CR/LF, identifiants ASCII | Opérationnel sur les fixtures | Les identifiants Unicode sont rejetés; la plage des flottants est limitée par `strtod` et ses erreurs de plage |
| `NEWLINE`, `INDENT`, `DEDENT` | Opérationnel sur les fixtures | Quatre espaces; profondeur bornée par les tableaux internes du lexer |
| Variables `mut`, constantes `const`, portées et shadowing | Opérationnel sur les cas testés | Typage et règles limités à la grammaire courante |
| Types `Bool`, `String`, `Unit`, `i32`, `i64`, `u32`, `u64`, `f32`, `f64` | Opérationnel dans le sous-ensemble testé | Les autres noms réservés dans `keywords.txt` ne sont pas des types Vitte utilisables |
| Inférence locale/globale initialisée et tableaux littéraux | Partiellement opérationnel | Un tableau vide ne s’infère pas; conversions et promotions restent restreintes |
| Opérateurs | Opérationnel pour les productions de l’EBNF | Pas de bitwise/décalage; pas de conversions explicites génériques |
| Conditions, `elif`/`else`, `while`, `for` par intervalle, `break`/`continue` | Opérationnel sur les fixtures | Pas de boucle `for` avec pas configuré |
| Procédures et retours | Opérationnel pour les signatures testées | Retour de valeur annoté; procédures imbriquées refusées (`parse.c:730`) |
| Déclarations `extern` et interop C | Opérationnel sur macOS ARM64 | ABI non validée hors de l’hôte; contraintes de layout QBE spécifiques aux architectures |
| Structures | Partiellement opérationnel | Déclarations et layouts; pas de sélection de champ ni de littéral de structure dans la syntaxe source actuelle |
| Structures génériques | Partiellement opérationnel | Un seul paramètre de type; substitution des champs; instanciations récursives par valeur rejetées |
| Procédures génériques | Non implémenté | Aucune syntaxe ni spécialisation générique de procédure |
| Tableaux fixes et multidimensionnels | Opérationnel pour les cas testés | Pas de tableaux dynamiques; plusieurs API standard sont limitées à `i32[4]` ou `i32[2][3]` |
| Pointeurs typés, mutables/const, imbriqués et nullables | Partiellement opérationnel | Pas de suivi de durée de vie, d’emprunt, d’unicité ni de raffinement de nullabilité; déréférencement brut potentiellement invalide |
| Allocation et libération exposées au langage | Non implémentées | `alloc`/`free` sont réservés par le lexer, mais ne sont pas des productions utilisables du parser; les helpers runtime ne forment pas une API Vitte |
| Imports `.vitl`, dépendances et cycles | Opérationnel sur les tests | Noms simples, sans alias ni accès qualifié |
| Gestion d’erreurs | Partiellement opérationnelle | Diagnostics lexicaux, syntaxiques et sémantiques; pas de `Result`, exception ou propagation d’erreur générale |
| Génération QBE et exécutable natif | Opérationnelle sur macOS ARM64 pour les exemples | Aucune preuve de compatibilité native sur les autres OS/ABI |

`syntax/keywords.txt` et la production `keyword` de `syntax/grammar.ebnf`
contiennent chacun 76 mots-clés uniques; une comparaison exacte des deux
ensembles n’a relevé aucun écart. Cela signifie aussi que plusieurs mots
réservés (hérités ou futurs) ne correspondent à aucune construction acceptée
par le parser actuel; ils ne peuvent pas servir d’identifiants.

## Bibliothèque standard

Les neuf exemples autonomes passent sur l’hôte. Cela vérifie les API qu’ils
appellent, pas chaque combinaison d’erreurs système ou chaque entrée hostile.

| Module | API réellement observée | État / limite |
| --- | --- | --- |
| `core` | Types, booléens, conversions, assertions, limites, arithmétique vérifiée/saturante, pointeurs, tableaux et opérations mémoire fixes | Fonctionnel pour les API concrètes testées; pas de génériques de procédures, allocation Vitte, buffer dynamique, pointeur arithmétique ou borrow checking |
| `array` | Longueur, somme, recherche, reverse pour `i32[4]` | Wrappers fixes, pas d’algorithmes génériques |
| `mem` | Zéro et copie de `i32[4]` | Aucun accès générique à des plages mémoire |
| `string` | Égalité, vide, longueur en octets UTF-8, préfixe et sous-chaîne | Pas de mutation ni de gestion Unicode par caractères |
| `math` | Fonctions `f64` usuelles via libm, min/max `i32` | Dépend du runtime C/libm de l’hôte |
| `io` | Écriture et écriture avec saut de ligne | Pas de lecture de flux |
| `fs` | Existence, taille, écriture et suppression | Pas de lecture de fichier ni parcours de répertoire |
| `os` | PID, présence d’une variable d’environnement, sortie | Pas d’accès aux valeurs d’environnement ou aux arguments |
| `time` | Secondes et millisecondes Unix | Horloge civile, non monotone |

Les pointeurs bruts ne sont pas une abstraction mémoire sûre : une adresse peut
être invalide ou avoir une durée de vie terminée. Les vérifications de bornes
des tableaux Vitte ne sécurisent pas les accès par pointeur. Le runtime C
délègue `memcpy`, `memmove` et `memset` à la libc et suppose des arguments
valides.

## Compatibilité par système et architecture

| Plateforme | Configuration/émission observée | Compilation, lien et exécution native de Vitte |
| --- | --- | --- |
| macOS Apple Silicon ARM64 | Configuration macOS; QBE `arm64_apple` | **Testée** : `make check`, ABI C et neuf exemples |
| macOS Intel x86_64 | Configuration macOS et QBE `amd64_apple` disponibles | Non testée sur matériel/runtime Intel; émission QBE seulement |
| Linux x86_64 | Configuration Linux et cible QBE `amd64_sysv` | Non testée; compatibilité configurée, non certifiée |
| Linux ARM64 | Configuration Linux et cible QBE `arm64` | Non testée; aucune chaîne de lien ARM64 exécutée |
| FreeBSD x86_64 | Configuration et mapping `amd64_sysv` | Non testée |
| FreeBSD ARM64 | Configuration/mapping présents dans le driver | Non testée |
| Windows x86_64 | QBE `amd64_win` émet un assembleur pour l’IR témoin | **Non pris en charge** par le driver natif; chaîne POSIX/compilateur/runtime Windows non implémentés |
| Linux RISC-V 64 | QBE `rv64`; driver sélectionne cette cible sur Linux | Émission QBE testée; pas de cross-assembler, runtime, linker ni exécutable testés |
| i386 | QBE local répond `unknown target 'i386'` | Non pris en charge par le QBE présent |

QBE est ici vérifié comme générateur IL-vers-assembleur pour six noms de cible.
La cible `amd64_win` dans QBE ne constitue pas un port Windows du compilateur.
Le modèle d’architecture de QBE observé ne propose pas i386. Les autres
plateformes restent des configurations ou des hypothèses jusqu’à des tests
sur leurs toolchains réelles.

## Build, installation, dépendances et reproductibilité

Le build exige un compilateur C11, `make`, QBE pour les tests natifs, un
assembleur/linker système, une shell POSIX, `sed`, `install` et la libc/libm.
Le runtime compilé est C11. Le dépôt ne fixe pas de versions minimales de ces
outils dans une déclaration de dépendances.

En local, l’environnement était Darwin ARM64, Apple Clang 21.0.4.1, GNU Make
3.81 et `/opt/homebrew/bin/qbe`. `gcc --version` désigne lui aussi Apple Clang
sur cette machine; aucun GCC GNU indépendant n’a été testé. La version de QBE
n’est pas exposée par `qbe -h`.

Un clone n’a pas `config.mk` si le `.gitignore` actuel est appliqué; le
Makefile inclut ce fichier obligatoirement. Le README donne l’étape de copie
depuis `configs/macos.mk` ou `configs/linux.mk`; les manifests CI font de même.
Le README ne donne cependant pas de procédure d’installation de QBE ni de
version minimale conseillée.

Les manifests `.builds/*.yml` cloneraient l’image `latest` et la branche par
défaut du dépôt QBE (`git://c9x.me/qbe.git`), sans commit, version ni checksum
épingué. Le résultat d’un build CI peut donc changer sans modification du
dépôt Vitte. Aucun build bit-à-bit reproductible, archive de release ou
clonage réseau depuis zéro n’a été vérifié ici.

## Anomalies et risques inventoriés

Les niveaux décrivent le risque observé dans cet audit : **élevé** signifie
qu’un chemin valide et courant produit déjà un comportement indéfini ou bloque
la publication; **moyen** signale une lacune importante de vérification ou de
traçabilité; **faible** est une dette/documentation sans échec fonctionnel
reproduit. Les remarques marquées « à confirmer » ne sont pas présentées comme
des bugs prouvés.

### AUD-001 — Conversion flottante hors plage avec comportement indéfini

- **Gravité initiale : élevée; défaut bloquant désormais corrigé.**
- **État : corrigé et vérifié après l’audit, sur macOS Apple Silicon.**
- **Fichier/fonction :** `src/check.c:1321-1322`, `check_expr_literal`;
  `type_create_flexible` est déclaré dans `src/types.c:784` avec des bornes
  `int64_t`.
- **Cause :** la valeur de `STORAGE_FCONST` est transmise implicitement comme
  deux `int64_t` de bornes. Une conversion flottant-vers-entier hors plage
  représentable est indéfinie en C.
- **Reproduction historique :** avant correction, `UBSAN_OPTIONS=halt_on_error=1
  VITTE_ROOT="$PWD" .bin/vitte check package/core/limits.vitl` après build UBSan
  signalait `3.40282e+38`, correspondant à `CORE_F32_MAX`, puis terminait par
  `134`. La reproduction passe maintenant après le build ASan/UBSan strict.
- **Conséquence :** compilation d’un programme valide peut déclencher UB,
  dépendre du compilateur hôte ou produire un résultat imprévisible.
- **Correction effectuée :** le littéral flottant garde sa valeur `double` et
  reçoit des bornes neutres dans le type flexible. Le fixture couvre les
  limites normales `f32`/`f64`; la suite active l’arrêt sur erreur UBSan.
- **Dépendances :** aucune; cette anomalie a été corrigée, mais la vérification
  reste limitée à l’hôte et aux chemins effectivement testés.

### AUD-002 — Lien vers une documentation absente

- **Gravité : moyenne; non bloquant pour compiler.**
- **Fichier/fonction :** `README.md:126-128`.
- **Description :** le README lie `docs/ebnf-coverage.md`, mais `docs/` ne
  contient que `platforms.md`.
- **Conséquence :** la table de correspondance production EBNF/code/tests
  promise au nouvel utilisateur est inaccessible; l’audit de couverture
  syntaxique n’est pas reproductible depuis cette documentation.
- **Reproduction :** `test -e docs/ebnf-coverage.md` échoue.
- **Correction recommandée :** créer la table promise ou retirer/corriger le
  lien après validation de la couverture.

### AUD-003 — Documentation de validation mémoire non étayée

- **Gravité : faible à moyenne.**
- **Fichier/fonction :** `README.md:129-130`, `docs/platforms.md`.
- **Description :** le README dit que `docs/platforms.md` fournit les « memory
  checks ». La rédaction initiale de ce rapport ne consignait pas la passe
  sanitizer; `docs/platforms.md` décrit maintenant la commande, l’hôte, le
  résultat et la limite LSan.
- **Conséquence initiale :** la documentation de la passe n’était pas
  reproduisible depuis le fichier lié; cette lacune est maintenant corrigée.
- **État : corrigé** par la documentation de la passe ASan/UBSan stricte dans
  `docs/platforms.md` et la présente mise à jour.

### AUD-004 — Commentaire EBNF contradictoire sur `?`

- **Gravité : faible.**
- **Fichier/fonction :** `syntax/grammar.ebnf:94`, `syntax/grammar.ebnf:202-205`.
- **Description :** `pointer_type` autorise `*T?`, et les tests couvrent les
  pointeurs nullables, tandis que le commentaire affirme que l’opérateur
  postfixé `?` n’est pas implémenté.
- **Conséquence :** la frontière entre nullabilité des pointeurs et opérateur
  postfixé général est ambiguë pour les lecteurs.
- **Correction recommandée :** préciser dans le commentaire que seule la forme
  de pointeur nullable est prise en charge, si c’est bien l’intention.

### AUD-005 — Risque que les nouveaux tests ne soient pas ajoutés au dépôt

- **Gravité : moyenne; statut Git non vérifiable dans cet instantané.**
- **Fichier/fonction :** `.gitignore:4-9`.
- **Description :** `tests/*` ignore les sous-répertoires immédiats. Seuls
  `tests/vitte/`, `tests/*.c` et `tests/run` sont explicitement réinclus;
  `tests/parser/`, `tests/semantic/`, `tests/cli/` et `tests/stdlib/` ne le
  sont pas par ces règles.
- **Conséquence :** si ces fichiers ne sont pas déjà suivis, Git peut omettre
  les harnesses requis par `make check` et les prochaines fixtures.
- **Reproduction recommandée dans le clone Git réel :**
  `git check-ignore -v tests/parser/run tests/semantic/run tests/cli/run
  tests/stdlib/run` et `git ls-files tests/`.
- **Limite :** aucune conclusion sur le statut réellement suivi n’est possible
  car le répertoire fourni n’a pas de `.git`.
- **Correction recommandée :** vérifier le clone publiable, puis ajuster les
  exceptions sans retirer les fixtures nécessaires.

### AUD-006 — Dépendance QBE non épinglée dans la CI

- **Gravité : moyenne; reproductibilité non satisfaite.**
- **Fichiers/fonction :** `.builds/alpine.yml`, `.builds/freebsd.yml`,
  `.builds/netbsd.yml`, `.builds/openbsd.yml`.
- **Description :** les manifests récupèrent QBE depuis sa branche par défaut
  via `git://c9x.me/qbe.git` et utilisent des images `latest`; aucun commit ou
  checksum n’est fixé.
- **Conséquence :** deux builds identiques du dépôt peuvent utiliser un QBE ou
  un système différent. La compatibilité exacte du backend ne peut pas être
  reproduite à partir du dépôt seul.
- **Correction recommandée :** épingler une révision QBE et des images/outils
  CI, ou documenter une politique explicite de mise à jour.

### AUD-007 — Périmètre de licence runtime à clarifier

- **Gravité : moyenne; revue juridique avant distribution binaire.**
- **Fichiers/fonction :** `LICENSE:39-50,127-139`, `rt/COPYING:1`,
  `rt/vitte.c:4`, `rt/vitte.h:4`, `README.md:16-19`.
- **Description :** le dépôt présente le compilateur comme GPL-3.0-only,
  l’interface et l’implémentation runtime portent SPDX
  `GPL-3.0-or-later`, et `rt/COPYING` contient le texte MPL-2.0 sans notice de
  périmètre visible dans ces deux fichiers runtime. La licence supplémentaire
  indique que les composants peuvent avoir une licence distincte, mais le
  rattachement de `rt/COPYING` n’est pas explicite dans l’arborescence.
- **Conséquence :** le périmètre des notices redistribuées et la licence
  applicable au runtime lié aux programmes ne sont pas évidents pour un
  distributeur.
- **Limite :** l’audit ne tranche pas la validité juridique ni l’origine des
  fichiers faute d’historique Git.
- **Correction recommandée :** obtenir la provenance et confirmer explicitement
  le périmètre des licences/copyrights avant publication.

### AUD-008 — `make check` peut réussir sans vérifier le backend natif

- **Gravité : moyenne pour CI; aucun échec sur l’hôte audité.**
- **Fichier/fonction :** `Makefile:136-143`.
- **Description :** en absence de la commande QBE, la cible `check` affiche un
  message de tests natifs ignorés puis termine sans échec.
- **Conséquence :** une CI mal configurée peut être verte sans valider QBE,
  l’assembleur, l’édition de liens ou les exemples natifs.
- **Reproduction :** exécuter `make check` dans un PATH sans QBE; le code
  considère le skip comme succès.
- **Correction recommandée :** conserver un mode skip explicite pour les
  environnements volontaires et rendre QBE obligatoire dans les jobs de
  publication.

### AUD-009 — Cible `make uninstall` non testée et répertoires laissés en place

- **Gravité : faible.**
- **Fichier/fonction :** `Makefile:163-169`.
- **Description :** la cible du Makefile n’a pas été exécutée dans le cadre de
  l’audit initial et laisse les répertoires vides. L’installateur séparé sous
  `installer/` a depuis passé un test d’installation, réinstallation et
  désinstallation dans un préfixe temporaire; les fichiers modifiés sont
  préservés.
- **Conséquence :** le désinstallateur de l’installateur est vérifié sur macOS
  ARM64; le comportement propre à `make uninstall` reste à valider.
- **Correction recommandée :** ajouter un test ciblé pour `make uninstall` et
  décider si cette cible doit retirer les répertoires vides.

### Dette technique repérée, sans bug supplémentaire reproduit ici

Les marqueurs restants identifiés par recherche statique comprennent :

- `src/check.c:545` : cas limites de promotion et de flags de type;
- `src/check.c:972` : TODO de libération d’un initialiseur de constante;
- `src/check.c:2164` : le nom de fonction manque dans certains diagnostics;
- `src/check.c:3265` : cohérence des déclarations masquées non vérifiée;
- `src/expr.c:234,326` : égalité/hash de NaN non définis, avec assertions;
- `src/eval.c:456` : évaluation constante d’union laissée en assertion;
- `src/type_store.c:399,519,1075` : layouts incomplets pour champs de taille
  indéfinie, types flexibles et sémantique d’arrays extensibles;
- `src/mod.c:151` : libération de métadonnées inutilisées à clarifier;
- `src/qtype.c:168-175` : hypothèse que taille de pointeur et `size_t` ont le
  même type QBE, explicitement signalée comme non universelle;
- `src/emit.c:348` : émission d’offset de symbole marquée dépendante de
  l’architecture;
- `src/gen.c:2280` : contrainte des types variadiques QBE non vérifiée ici.

Ces chemins proviennent en partie de l’infrastructure Harec et ne sont pas
tous accessibles par la grammaire Vitte actuelle. Leur présence n’établit pas
qu’un programme Vitte valide les déclenche; ils demandent une vérification
ciblée avant d’élargir le langage.

## Utilisation par un nouvel utilisateur

Sur macOS Apple Silicon avec les outils déjà disponibles et QBE dans `PATH`,
les commandes suivantes ont été validées ou sont les équivalents documentés
du chemin réellement testé :

```sh
cp configs/macos.mk config.mk
make clean
make
make check
make PREFIX="$HOME/.local" BINDIR="$HOME/.local/bin" install
"$HOME/.local/bin/vitte" check examples/stdlib/core_example.vit
"$HOME/.local/bin/vitte" run examples/stdlib/core_example.vit
```

Le build propre et l’installation temporaire ont été exécutés avec les
configurations équivalentes `PLATFORM=macos ARCH=aarch64 CC=clang`; les
commandes ci-dessus avec `cp` et le préfixe personnel n’ont pas été exécutées
textuellement. Le README documente `build`, `run`, `check` et `emit-ir`. Le
driver installé retrouve le runtime et les modules `.vitl` sous son préfixe.
L’appel direct à `vittec` pour un import standard requiert `VITTE_PATH`, ce qui
est documenté.

`installer/README.md` documente maintenant l’installation de QBE 1.3 épinglée
par archive et checksum, en plus des commandes d’installation Vitte. La
version de QBE dans les manifests CI reste à épingler. Les commandes
FreeBSD/BSD sont présentes dans les manifests CI mais n’ont pas été exécutées
localement; la cible distincte `make uninstall` reste non testée.

## Verdict obligatoire

| Question | Réponse fondée sur les vérifications |
| --- | --- |
| Le compilateur est-il compilable ? | **Oui sur macOS ARM64** avec Apple Clang 21; GCC GNU distinct non testé. |
| Est-il installable ? | **Oui sur macOS ARM64** dans un préfixe temporaire; l’installateur est vérifié de bout en bout. |
| Le langage est-il utilisable ? | **Oui, expérimentalement** pour le sous-ensemble documenté et testé. |
| La grammaire est-elle entièrement implémentée ? | **Pas comme langage complet**; le dépôt décrit un sous-ensemble, et sa couverture n’est pas publiée dans le fichier EBNF lié par le README. |
| La bibliothèque standard est-elle opérationnelle ? | **Partiellement** : les neuf exemples passent sur l’hôte, mais les modules ont des API spécialisées et des fonctions manquantes documentées. |
| `core` est-il suffisamment complet ? | **Pour les exemples concrets seulement**; il n’offre pas une bibliothèque générique ou un modèle d’ownership sûr. |
| La gestion mémoire est-elle fiable ? | **Partiellement vérifiée** : ASan/UBSan strict passe sur les suites exécutées et AUD-001 est corrigé; LSan n’est pas disponible sur cet hôte, et les pointeurs bruts n’ont pas de suivi de durée de vie. |
| Les programmes générés sont-ils corrects ? | **Les fixtures testées produisent leurs résultats attendus sur macOS ARM64**; aucune garantie générale ou multiplateforme. |
| Le projet est-il portable ? | **Configurations présentes, portabilité non certifiée** hors macOS ARM64; Windows/i386 non supportés par la chaîne observée. |
| Prêt pour publication officielle ? | **Non.** |

### Verdict final : **Utilisable expérimentalement**

Le verdict est limité aux faits suivants : le frontend compile les fixtures,
QBE émet le code, la chaîne native locale lie et exécute les programmes
attendus, le driver installé retrouve la bibliothèque standard, et AUD-001
est corrigé puis vérifié par ASan/UBSan strict sur macOS ARM64. La publication
reste bloquée par les réserves ouvertes, notamment la revue des
licences/provenances, la traçabilité Git et la validation native
multiplateforme. LSan n’est pas revendiqué; la cible `make uninstall`, les
liens/documentations restants et les builds natifs des autres plateformes
doivent également être vérifiés.

## Feuille de route avant v0.1.0 publique

1. AUD-001 est corrigé : le fixture couvre les limites normales `f32`/`f64`, et
   `make check` force UBSan à s’arrêter sur un diagnostic. Étendre cette
   couverture aux autres opérations flottantes quand elles sont représentées
   dans la syntaxe actuelle.
2. Vérifier les fuites et UB avec ASan/LSan/UBSan sur les chemins d’erreur du
   parser, des imports et de la sémantique, ainsi que sur les exécutables natifs.
3. Vérifier le vrai dépôt Git : fichiers suivis, sous-modules, exceptions
   `.gitignore`, copyrights Harec et provenance de `rt/COPYING`.
4. Résoudre AUD-007 avec une revue de licence et des notices de distribution
   cohérentes.
5. Épingler QBE et la base CI; publier les versions minimales des outils et les
   étapes d’installation exactes.
6. Corriger les liens EBNF et documenter chaque production avec son test.
7. Ajouter des jobs bloquants pour QBE/native et tester au moins Linux x86_64,
   macOS Intel, macOS ARM64 et FreeBSD x86_64; annoncer les autres seulement
   après tests de lien/exécution.
8. L’installateur autonome a passé un test install/réinstall/désinstallation
   dans un préfixe jetable sur macOS ARM64; tester séparément la cible
   `make uninstall`.
9. Pour chaque candidat, exiger `make clean`, `make check` (UBSan strict), les
   neuf exemples natifs et les vérifications d’ABI avant de qualifier le build
   de candidat à publication.
