# Infrastructure de tests et CI

## État et méthode

Cette documentation décrit les tests présents dans le dépôt et les validations réellement exécutées le 17 décembre 2026. Elle ne présente pas les plateformes déclarées dans un workflow comme déjà testées : un workflow ajouté doit encore avoir été exécuté par GitHub Actions avant que son résultat puisse être affirmé.

Les suites existantes restent à leur place. `make check` construit les binaires demandés, exécute ensuite chaque suite indépendamment et continue après un échec. La commande retourne un code non nul si le build ou une suite échoue. `make test` est un alias de `make check`.

```sh
make clean
make check
```

Le lanceur `tests/infrastructure/run.py` utilise uniquement la bibliothèque standard Python (Python 3.10 ou plus récent). Il fixe un délai maximal par suite, isole les flux d’entrée et les journaux, et sait classifier `PASS`, `FAIL`, `SKIP`, `XFAIL`, `XPASS`, `TIMEOUT`, `CRASH` et `ERROR`. Les suites ignorées ne sont jamais comptées comme réussies. Les tests générés par fuzz smoke ne sont que vérifiés par le compilateur : aucun programme généré n’est exécuté.

Exemples :

```sh
python3 tests/infrastructure/run.py --list
python3 tests/infrastructure/run.py --filter parser,diagnostics
python3 tests/infrastructure/run.py --filter runtime --timeout 120 --verbose
python3 tests/infrastructure/run.py --jobs 8 --seed 42 --repeat 2 --random-order
python3 tests/infrastructure/run.py --quiet --report-dir /tmp/vitte-report
```

`--fail-fast` est utilisable avec `--jobs 1`; le lanceur refuse de le combiner au parallélisme, car plusieurs suites seraient déjà parties. `--seed` contrôle le générateur et l’ordre aléatoire. `--repeat` répète les suites sélectionnées, mais ne reconstruit pas le compilateur.

## Suites découvertes

`make check` orchestre les unités suivantes :

| Suite | Vérification |
| --- | --- |
| `build` | Reconstruction des exécutables et binaires C requis; journal conservé même si le build échoue. |
| `test-runner` | Classification des codes de sortie, XFAIL/XPASS et sérialisation JUnit. |
| `fuzz-smoke` | 48 sources déterministes couvrant tokens, indentations, identifiants longs, parenthèses et chaînes; graine par défaut `20261217`. |
| `runtime-c`, `memory-runtime-c` | Tests C du runtime et de l’allocateur mémoire. |
| `lexer-c`, `parser` | Tests C directs du lexer et du parser, plus fixtures de grammaire. |
| `diagnostics` | Identifiants, catégories, plages, formats JSON/SARIF, couleurs, erreurs importées et limites d’erreurs. |
| `semantic`, `compiler-language` | Fixtures positives et négatives du typage et de la compilation. |
| `cli` | Options, codes retour, version, sortie IR et messages d’usage. |
| `editor-tools` | Tests des outils d’analyse, navigation, snippets, LSP et diagnostics des buffers non enregistrés. |
| `qbe-native`, `stdlib`, `memory-vitte` | Génération et exécution natives, exemples de bibliothèques et intégration mémoire. |

Inventaire statique présent au moment de l’audit : 33 fichiers positifs `tests/vitte/*.vit`, 81 cas `tests/vitte/negative/*.vit`, 10 modules `.vitl` sous `tests/`, 2 fixtures positives du parser, 18 fixtures négatives du parser, 47 modules `.vitl` dans `package/`, 11 sources C dans `tests/`. La suite C du lexer a cinq groupes de tests nommés. Ces nombres décrivent les fichiers/groupes, pas un nombre global d’assertions exécutées : plusieurs scripts rejouent certains fichiers pour des vérifications différentes.

Les scripts shell historiques ne publient pas leurs assertions individuelles sous forme de résultats structurés. Par conséquent, `report.json` et JUnit comptent honnêtement les **invocations de suites**, et non un nombre inventé de tests internes. L’instrumentation par cas et les snapshots AST ne sont pas encore généralisés.

## Rapports

Chaque invocation crée `.cache/test-reports/` avec :

- `report.txt` et `report.md` pour lecture humaine ;
- `report.json` avec plateforme, architecture, version Vitte, compilateur C, QBE, durées, statuts et journaux ;
- `junit.xml` pour les systèmes CI ;
- `report.html` pour consultation locale ;
- `build.log` et `logs/` avec les sorties complètes des suites.

Les journaux ne sont pas publiés automatiquement en release. La version QBE apparaît comme inconnue, car le binaire QBE disponible ici n’expose pas de commande de version exploitable ; le chemin détecté est enregistré.

## CI ajoutée et workflows existants

`.github/workflows/ci.yml` ajoute :

- matrice GCC/Clang sous Ubuntu x86_64, Ubuntu ARM64, macOS Apple Silicon et macOS Intel ;
- build et suites ASan + UBSan sous Ubuntu ;
- couverture GCC/gcovr du compilateur C (`src/`, `include/`) et du runtime C (`rt/`), en rapports XML et HTML séparés ;
- tests des intégrations éditeurs sous Ubuntu avec Vim et Emacs installés ;
- tests d’installateur isolés sur macOS avec QBE ;
- conservation des rapports même après échec.

`.github/workflows/installer-windows.yml` existait déjà. Il exécute les tests des scripts d’installation sur `windows-2022` et `windows-2025`, avec Windows PowerShell et PowerShell 7. Son travail de packaging reste manuel et requiert un artefact natif Windows validé. Ce workflow ne prouve pas que le compilateur natif Windows ou le backend PE/COFF fonctionne.

La matrice de `ci.yml` est une configuration déclarée, pas un résultat observé dans cette session. Aucun job GitHub Actions, runner FreeBSD, Windows ARM64 ou build croisé n’a été exécuté ici. Les tests d’installation Linux/macOS ne certifient pas toutes les distributions ou versions des systèmes.

### Matrice de preuves de plateforme

| Plateforme | Preuve disponible | État honnête |
| --- | --- | --- |
| macOS 26.7.4 ARM64 | Build local propre et suites exécutées dans cette session; 11/15 unités passent. | Partiellement vérifiée; les quatre échecs de bibliothèque empêchent une certification complète. |
| macOS x86_64 | Runner `macos-15-intel` déclaré dans Actions, sans exécution observée. | Non testée dans cette session. |
| Linux x86_64 | `docs/platforms.md` consigne un test d’installation Arch sous émulation; le processus natif a échoué avec le statut 139. | Partiellement vérifiée dans des travaux antérieurs; non rerun ici. |
| Linux AArch64 | `docs/platforms.md` consigne des essais conteneurisés Debian, Fedora, Arch, openSUSE et Alpine; sous Docker sur hôte Apple Silicon. | Preuve antérieure partielle en émulation, pas une validation sur machine ARM native; non rerun ici. |
| Linux RISC-V 64 | Assemblage QBE émis selon `docs/platforms.md`; chaîne système et exécution non vérifiées. | Partiellement configurée, non validée à l’exécution. |
| Windows x86_64 | Workflow existant prévu pour les scripts d’installation sur Windows Server 2022/2025; pas d’exécution observée dans cette session. Le driver/runtime natif Windows est documenté comme non pris en charge. | Installateur non vérifié ici; compilateur natif non pris en charge dans l’état actuel. |
| Windows ARM64 et x86 | Aucun runner de compilation correspondant; aucune cible Vitte/chaîne runtime native validée. | Non testées; compilateur natif non pris en charge. |
| FreeBSD, NetBSD, OpenBSD, DragonFly | Configurations/targets consignés dans `docs/platforms.md`, sans résultat d’exécution dans cette session. | Non testées ici. |

Les résultats historiques cités dans `docs/platforms.md` ne remplacent pas le résultat courant : le code de bibliothèque a évolué et la reconstruction actuelle échoue sur les diagnostics listés ci-dessous.

## Résultats réellement mesurés

Environnement local : macOS 26.7.4, `arm64`, Apple clang 21.0.0 (build `clang-2100.5.3.3`), Python 3.15.2, QBE trouvé dans `/opt/homebrew/bin/qbe`, Vitte `1.0_12.2026`. La CLI QBE n’a pas fourni sa version.

Après `make clean && make check`, le build C s’est achevé. **11 suites sur 15 ont réussi; 4 ont échoué; aucune n’a été ignorée, expirée ou arrêtée par un crash.** `make check` retourne correctement un code non nul. Voir les rapports générés dans `.cache/test-reports/` sur la machine ayant exécuté la commande.

Les quatre échecs sont des défauts actuels de compilation de modules standard, et non des tests désactivés :

- `semantic`, `compiler-language` et `qbe-native` bloquent sur `package/core/numeric.vitl` : deux diagnostics `E0300` à proximité des lignes 639 et 661, puis six `E0401` pour conversions implicites vers `f64` à proximité des lignes 2151, 2191, 2285, 2320, 2336 et 2655 ;
- `stdlib` bloque sur `package/core/arithmetic.vitl:1367` avec `E0300`.

La suite éditeurs `editors/tests/check.py` a réussi 4 tests et `editors/tests/test_tools.py` a réussi 16 tests après correction de l’adaptateur de diagnostics. Celui-ci demande maintenant le format `simple`, requis par son parseur d’une ligne. `bash installer/tests/run.sh` a validé 16 contrôles sur macOS ARM64; le test de syntaxe PowerShell a explicitement été ignoré parce que `pwsh` n’était pas installé. Ces deux scripts ont été lancés séparément et leurs résultats ne sont pas inclus dans le compte des 15 unités de `make check`.

Une reconstruction instrumentée Clang ASan + UBSan a également été exécutée. Les tests runtime C, mémoire C, lexer, parser, diagnostics et mémoire Vitte ont fonctionné sans rapport sanitizer; le même blocage standard a fait échouer les suites sémantiques, langage, QBE et stdlib. Le fuzz smoke a exécuté 48 entrées avec le compilateur instrumenté, graine `20261217`, sans crash ni timeout. Les binaires ont ensuite été reconstruits en configuration normale.

Aucune mesure de couverture n’a été produite localement, aucun benchmark comparatif n’a été exécuté, et aucun fuzzing prolongé n’a été lancé. Le workflow gcovr est préparé pour une exécution CI mais ses pourcentages ne sont pas connus. Aucune couverture Vitte n’est prétendue.

## Limites restantes

- Les défauts de `numeric.vitl` et `arithmetic.vitl` empêchent actuellement `make check` de réussir complètement et empêchent des exemples stdlib et natifs concernés de s’exécuter.
- Le runner agrège des scripts en unités de suite; beaucoup de scripts s’arrêtent au premier cas fautif. Des résultats par fixture, métadonnées dédiées, comparaison stdout/stderr/code de sortie normalisée et snapshots AST doivent être ajoutés progressivement.
- Le lanceur est un outil de dépôt, pas une commande publique `vitte test` ou `vitte bench`. Le driver `scripts/vitte` n’a pas été modifié.
- Le fuzzing est un smoke déterministe borné, sans corpus versionné, minimisation automatique, limite mémoire, AFL++ ou libFuzzer.
- Le job de couverture distingue compilateur C et runtime C; aucun seuil n’est fixé avant d’avoir une baseline CI réelle. Les sanitizers instrumentent le C compilateur/runtime, pas le code QBE généré comme tel.
- Les tests unitaires directs AST, tables de symboles, système de types et codegen restent incomplets. Les tests FFI/ABI, réseau, threads, stress, propriétés/différentiels et nombreuses applications ne sont pas consolidés.
- Les benchmarks présents sont exploratoires et ne constituent pas une baseline reproductible.
- Les tests multiplateformes sont des jobs prévus; FreeBSD, Windows ARM64 et autres cibles restent non vérifiés dans cette exécution. Le backend QBE n’établit pas à lui seul la compatibilité PE/COFF Windows.
- Les tests d’installateurs et éditeurs sont partiels, et leur succès local ne remplace pas leur exécution sur les runners correspondants. La validation des installateurs de toutes les distributions et des opérations de mise à jour/désinstallation en VM reste à faire.
- L’extraction et l’exécution automatique des exemples de documentation, la validation de release/reproductibilité et les rapports de performance restent à implémenter.

Les rapports d’audit disponibles à la racine incluent `TYPE_SYSTEM.md`, `IO_SYSTEM.md`, `MEMORY_SYSTEM.md`, `DIAGNOSTICS_SYSTEM.md` et `STDLIB.md`. `COMPILER_AUDIT.md` et `STANDARD_LIBRARY.md` n’existent pas sous ces noms; aucun contenu n’a été supposé à leur place.
