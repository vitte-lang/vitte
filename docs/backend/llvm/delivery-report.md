# Rapport de livraison — migration LLVM et outillage Vitte

**État observé au 31 décembre 2026.** Ce rapport décrit les artefacts présents dans les deux worktrees locaux et les résultats enregistrés. Il ne constitue pas une déclaration de conformité complète ni une validation de publication.

## Comment lire les résultats

- **Vérifié** : un build, test ou benchmark local a produit une preuve enregistrée.
- **Partiel / non vérifié** : l’implémentation existe ou un sous-ensemble a passé des contrôles, mais la surface entière ou les plateformes visées ne sont pas couvertes.
- **Objectif futur** : critère souhaité, sans résultat acquis.
- **Hypothèse** : explication plausible qui doit encore être mesurée ou confirmée.

Les commandes et mesures ci-dessous sont celles de macOS ARM64, sauf mention explicite. Un objet produit pour une autre cible ne prouve ni son édition de liens, ni son ABI à l’exécution, ni le fonctionnement du runtime.

## Architecture

### Architecture initiale documentée

Le compilateur historique utilisait un frontend C et le vérificateur de types Vitte, puis abaissait le programme vers l’IR de QBE. QBE produisait le code objet ou assembleur natif; le pilote C et le runtime Vitte participaient à l’édition de liens. Les résultats historiques de benchmark couvrent des étapes QBE, mais leur provenance ne permet pas une comparaison complète de chaque phase avec LLVM.

### Architecture actuelle

Le frontend et le vérificateur restent en C. Le frontend crée une représentation typée indépendante d’LLVM; le compilateur abaisse ensuite cette représentation vers LLVM IR, vérifie le module, applique les pipelines LLVM demandés et émet bitcode, assembleur ou objets natifs. Le pilote de projet assemble les objets avec le runtime et les bibliothèques système. Make et CMake sélectionnent le même toolchain LLVM; le backend natif fonctionnel ne dépend plus de QBE.

Le dépôt contient aussi un VFS pour superposer les documents de l’éditeur aux sources disque, des identifiants et index sémantiques, un graphe de requêtes incrémentales indépendant d’LLVM, des caches versionnés, un ordonnanceur de tâches et un serveur JSON-RPC persistant. L’intégration du cache LLVM réutilise des résumés d’interfaces et certains objets; elle ne réutilise pas encore l’AST, les expressions typées, le HIR et les diagnostics sérialisés. Le serveur natif analyse chaque document à son ouverture ou à une nouvelle version, garde le snapshot dans son processus et sert les requêtes LSP prises en charge sans relancer l’analyse à chaque curseur. L’API générale `vitte/semanticQuery` et l’analyse incrémentale entre versions restent absentes.

## Dépendances et versions

| Sujet | État |
| --- | --- |
| QBE | **Vérifié :** supprimé du graphe fonctionnel Make/CMake du nouveau compilateur. Des recettes de distribution externes et des références historiques peuvent encore le mentionner. |
| LLVM | **Vérifié :** dépendance de développement requise, découverte localement via `llvm-config`/CMake; LLVM n’est pas téléchargé ni embarqué par défaut. |
| LLVM pris en charge | **Vérifié :** 23.1.8, build et tests natifs sur macOS ARM64 uniquement. |
| LLVM 22.1.8 | **Candidat seulement :** déclarations C auditées dans les en-têtes amont; aucun build ni test runtime du compilateur. |
| LLVM 23.1.0–23.1.7 et autres versions | **Non vérifié :** aucun support revendiqué. |
| Liaison LLVM | Les builds partagés sont le chemin local vérifié. Le mode statique est configuré, mais aucune matrice multiplateforme n’est établie ici. |
| JIT | API ORC facultative; les capacités du binaire local indiquent `jit:false`. AOT n’a pas besoin d’ORC à l’exécution. |
| Dépendances ajoutées | LLVM C API, et petit pont C++ vers le registre public LLVM MC pour valider CPU/features. Le compilateur garde une construction autonome par rapport à `libvitte`. |
| Dépendances externes de distribution | **Partiel :** les dépôts Homebrew/MacPorts et certaines recettes APT sont hors de ce dépôt ou encore liés à l’ancien état. Aucun paquet n’a été publié. |

La version minimale configurée est 23.1.8. Elle ne doit pas être interprétée comme une promesse pour toutes les distributions LLVM 23.x avant validation locale de leur build et de leurs tests.

## Fonctionnalités migrées et limites

### Migré et vérifié sur l’hôte

- Génération LLVM IR, vérification avant et après optimisation, émission d’objets et exécution de programmes natifs couverts par les suites locales.
- Niveaux `-O0`, `-O1`, `-O2`, `-O3`, `-Os` et `-Oz` pour les fixtures natives maintenues; les résultats sont comparés au comportement `-O0`.
- Abaissement conservateur : pas de promesses entières `nsw`/`nuw`, fast-math ou aliasing ajoutées sans garantie du langage; les cas de champs typés utilisent un GEP `inbounds` ciblé.
- Types scalaires, pointeurs, tableaux, slices et structures dans les cas testés; appels directs et externes, accès indexés, contrôles de flux et boucles couvertes.
- FFI et sous-ensemble ABI documenté; LTO et PGO ont des vérifications ciblées avec LLVM/Clang/LLD 23.1.8 sur l’hôte.
- Graphe incrémental sans dépendance LLVM, cache persistant versionné, limites de cache, publication atomique, invalidation de dépendances et ordonnanceur borné. Work stealing n’est pas utilisé.
- Profils `minimal`, `low-memory`, `balanced`, `performance` et `server`; leurs budgets sont des limites de ressources du compilateur, pas une limite RSS imposée au système d’exploitation.
- Runtime C, bibliothèque standard et `libvitte` couverts par les suites maintenues sur l’hôte. L’API de `libvitte` est disponible sans dépendance dynamique obligatoire pour construire `vittec`.

### Partiel ou restant

- La compilation incrémentale relance encore lexing, parsing, vérification des types et construction HIR du graphe complet. Aucun test de workspace de 100 000 fichiers n’est enregistré.
- La classification ABI générale des agrégats dépend de la cible. Les cas testés incluent scalaires/pointeurs, petites structures entières de tailles 1/2/4/8 sur ABI 64 bits, et `String`/`Slice` indirects. Structures de 16 octets, agrégats mêlant flottants et entiers, callbacks et appels variadiques ne sont pas pris en charge de façon générale.
- Des constructions analysées par le frontend restent refusées par le backend : notamment certaines boucles sur tableaux/itérateurs, les sorties de boucle avec valeur, le déballage de tuples et les initialiseurs globaux agrégés.
- Le mode serveur persistant conserve un snapshot sémantique par révision et répond aux fonctionnalités LSP prises en charge sans réanalyse par curseur. La matrice de l’extension classe désormais l’API éditeur comme **partielle** : l’API générale `vitte/semanticQuery`, l’incrémentalité entre révisions et le graphe exhaustif de références workspace manquent encore. Plusieurs fonctionnalités LSP restent partielles; la hiérarchie de types est indisponible. La matrice [`VitteLangVsCode/server/src/capability-matrix.json`](../../../../VitteLangVsCode/server/src/capability-matrix.json) est la référence pour les capacités exposées.
- Les sanitizers ont des options et contrôles ciblés, mais aucune campagne complète et enregistrée sur le compilateur et les programmes Vitte n’est fournie ici.
- Le packaging est partiel : Windows reste bloqué, le paquet macOS universel attend des preuves x86_64 et ARM64, et les dépôts de formules externes ne sont pas migrés dans ces worktrees.

## Résultats de compilation et tests

| Vérification | Résultat observé | Portée |
| --- | --- | --- |
| Build Make avec LLVM | Réussi | macOS ARM64, LLVM 23.1.8 |
| Build CMake avec LLVM | Réussi | macOS ARM64, même installation LLVM |
| `make check` | 22 suites passées, 0 échec, 0 ignorée, 194,66 s dans le rapport enregistré | Lexer/parser, sémantique, diagnostics, runtime, mémoire, stdlib, FFI, LLVM, LSP et CLI sur cet hôte |
| Vérification LLVM | Réussie dans les suites natives maintenues | Les modules sont vérifiés avant/après optimisation; ne couvre que les chemins exercés |
| LTO/PGO | Contrôles ciblés réussis | LLVM/Clang/LLD 23.1.8 et macOS ARM64 |
| LSP natif | Test Python enregistré réussi; test ciblé ajouté lors de cette reprise vérifie 24 hovers sans hausse de `analysisRuns` et avec hausse de `semanticRequests` | Framing, négociation, cycle de vie, diagnostics, positions UTF, paquets, formatage, effacement et réutilisation du snapshot |
| Extension VS Code | `npm test` réussi après correction des tests E2E; 78 tests unitaires et 46 tests VS Code réussis, 7 tests natifs DWARF en attente | VS Code 1.151.1, macOS ARM64; les tests en attente ne comptent pas comme réussis |
| Installation locale | Contrôles Darwin/ARM64 rapportés réussis | Ne valide pas l’installation sur les autres OS ni la publication des paquets |

Les suites ne constituent pas un corpus exhaustif de la spécification Vitte. Le nombre d’invocations de suites n’est pas le nombre d’assertions.

## Sanitizers et fuzzing

| Domaine | Résultat |
| --- | --- |
| ASan, UBSan, LSan, TSan, MSan du compilateur | **Non vérifié comme campagne complète.** La configuration et les cibles existent; aucun rapport d’exécution complet n’est présent dans les artefacts examinés. |
| Sanitizers des programmes générés | **Partiel.** Des vérifications ciblées d’IR et de disponibilité existent; pas de matrice runtime par sanitizer et plateforme. |
| Smoke fuzz intégré à `make check` | **Vérifié :** suite `fuzz-smoke` passée, 0,87 s dans le rapport. |
| libFuzzer étendu | Le journal local indique 1 000 itérations terminées en 11 s et aucun crash signalé par cette exécution. Le RSS observé avoisine 170 Mo. |
| État des artefacts de fuzz | **À trier :** des entrées nommées `crash-*` sont conservées dans le worktree (`.cache/fuzz/libfuzzer/artifacts/` et à la racine). Elles ne sont pas déclarées inoffensives ni toutes rejouées dans cette livraison. Un défaut UAF lié à la durée de vie des diagnostics est déjà documenté comme régression corrigée, mais cela ne remplace pas le tri de ces entrées. |
| AFL++ | Recettes documentées; aucune campagne AFL++ vérifiée dans ce rapport. |

## Benchmarks

Les données sont dans `benchmarks/compiler/results/`. La mesure après migration a été faite le 30 décembre 2026 sur un Apple M4 (10 CPU logiques, 16 Gio), macOS Darwin 25.6.0, Apple Clang 21.0.0, LLVM 23.1.8. Elle contient 101 échantillons après un échauffement, cache filesystem chaud, worktree sale et fixture backend de 251 octets / 11 lignes. Le relevé précède la dernière correction de noms de types exposés par le protocole éditeur. Les chiffres caractérisent donc ce binaire et cette fixture, pas une version publiée ni exactement le dernier état du worktree.

| Mesure enregistrée | P50 | P95 | P99 |
| --- | ---: | ---: | ---: |
| Démarrage du processus | 7,162 ms | 8,053 ms | 8,707 ms |
| Vérification frontend complète | 7,669 ms | 8,417 ms | 8,520 ms |
| Compilation complète | 99,784 ms | 105,428 ms | 141,025 ms |
| Émission d’objet natif | 11,275 ms | 12,159 ms | 12,402 ms |
| Édition de liens native | 29,620 ms | 30,825 ms | 31,390 ms |
| Initialisation LSP | 1,644 ms | 1,905 ms | 2,008 ms |
| Hover chaud, document déjà analysé | 0,062 ms | 0,074 ms | 0,095 ms |
| Completion chaude, document déjà analysé | 0,054 ms | 0,062 ms | 0,064 ms |
| Changement de document + diagnostics | 9,506 ms | 125,435 ms | 126,093 ms |
| Incrémental sans changement | 8,799 ms | 9,119 ms | 9,564 ms |
| Incrémental après édition locale | 13,985 ms | 15,070 ms | 32,031 ms |

Le compteur sémantique reste à une analyse avant et après 204 requêtes hover et completion dans cette sonde. Cela prouve l’absence de nouvelle analyse pour ces requêtes dans ce scénario; ce n’est ni une mesure de workspace froid ni la preuve d’un cache de réponses.

| Ressource / taille | Mesure locale |
| --- | ---: |
| RSS high-water du frontend | médiane 20,89 Mio |
| RSS high-water processus complet | médiane 39,30 Mio |
| Hausse high-water mesurée pendant LLVM IR | médiane 12,53 Mio |
| CPU compilation complète (user + system) | P50 96,496 ms; P95 101,327 ms; P99 129,843 ms |
| IR LLVM de la fixture | 534 octets |
| Objet natif | 1 088 octets |
| Exécutable lié | 99 056 octets |

Les RSS sont des high-water marks de processus; la hausse pendant LLVM n’est pas la taille du tas propre à LLVM. RSS du serveur LSP et processus enfants de l’éditeur de liens non mesurés. Les tailles de binaires concernent une fixture minimale.

La comparaison historique de la phase partagée `frontendCheck` indique 4,983 ms de médiane QBE (28 décembre, 11 échantillons) contre P50 LLVM de 7,446 ms (101 échantillons), soit **+49,44 % observés**. Une autre référence du 18 décembre donne +61,57 %. Les vieux relevés ne contiennent ni hash source ni commande exacte. Cela compare une phase frontend partagée; ce n’est pas une comparaison du backend QBE à LLVM. Aucun benchmark avant/après fiable de l’exécution native, de la mémoire, du CPU global ou de tous les stades backend n’est disponible.

**Hypothèse non confirmée :** l’écart de `frontendCheck` peut venir de changements du frontend, du binaire, de la machine ou de la méthode d’échantillonnage; les relevés historiques ne permettent pas d’en attribuer la cause à LLVM.

**Objectif futur :** atteindre les seuils de latence documentés sur de vrais espaces de travail, réduire les recalculs et caractériser plusieurs matériels. Les valeurs ci-dessus ne généralisent pas ces objectifs.

## Plateformes et compatibilité

| Plateforme/cible | Niveau de preuve |
| --- | --- |
| macOS ARM64, Apple M4, Darwin 25.6.0, LLVM 23.1.8 | **Hôte réellement construit et exécuté** pour les suites locales et mesures listées. |
| Linux x86_64/ARM64, macOS x86_64, Windows, FreeBSD et autres OS | **Pas d’exécution de ce worktree** établie ici. La CI et les matrices de packaging doivent encore fournir des résultats propres à chaque hôte. |
| 17 triples d’objets LLVM | **Émission d’objet seulement** : i386/i686/x86_64 Linux, ARMv6/ARMv7/AArch64 Linux, RISC-V 32/64, PowerPC 64/64le, MIPS64, SPARC V9, s390x, LoongArch64, WASI wasm32/64 et Windows x86_64 MSVC. |
| Trois triples 32 bits refusés | PowerPC, MIPS et SPARC 32 bits échouent sur l’incompatibilité de modèle de données avec le frontend 64 bits; ce ne sont pas des cibles prises en charge. |
| Matrice OS/format d’objet | 15 sorties de formats d’objet testées, notamment Linux, Apple, Windows, BSD, Solaris/illumos, Haiku, Android, WASI et freestanding. Aucune preuve de link/exécution croisée. |
| Raspberry Pi 3B+, DL360 G7/Xeon, Mac Intel, Linux i386, Linux ARM64 séparé | **Non disponibles / non testés** dans ce workspace. |

Il n’existe donc pas encore de matrice de compatibilité de release validée. Les seules revendications de runtime confirmées concernent le macOS ARM64 local. Les cibles croisées ne sont pas annoncées comme plateformes runtime compatibles.

## Runtime, bibliothèque standard, LSP et packaging

- **Runtime :** les suites C et Vitte du runtime et de la mémoire passent dans `make check` sur l’hôte. L’ABI C est partiellement vérifiée. Audit exhaustif de toutes les allocations, de la concurrence et de chaque ABI cible non terminé; aucun garbage collector obligatoire n’a été introduit.
- **Bibliothèque standard :** suite maintenue réussie sur l’hôte (100,56 s dans le rapport enregistré). Cela ne couvre pas tous les programmes de référence ni toutes les cibles.
- **LSP :** transport JSON-RPC persistant, snapshots sémantiques par version et plusieurs parcours VS Code testés. Un test ajouté vérifie que 24 hovers ne lancent pas de nouvelle analyse. L’API sémantique est partielle : elle n’offre pas encore de point d’accès général `vitte/semanticQuery`, et l’analyse complète est répétée après une modification de document. Ne pas annoncer une couverture complète des fonctionnalités 38–39.
- **Packaging :** scripts locaux de sélection LLVM et vérifications d’installation présents; aucune publication. Les recettes externes QBE, l’installateur Windows, le paquet universel macOS et les paquets par OS restent à adapter/tester. L’audit de licences runtime/redistribution doit être résolu avant toute redistribution.

## Fichiers modifiés

La liste exhaustive des chemins concernés est dans [`delivery-file-inventory.txt`](delivery-file-inventory.txt), séparée par dépôt. Les worktrees étaient déjà modifiés avant la reprise de ce rapport : cet inventaire décrit leur état courant, et **ne prouve pas l’auteur ni le moment de chaque modification**. Les sorties de build et caches sont exclus de la liste source; les entrées de fuzz conservées sont décrites plus haut.

Les zones concernées comprennent notamment le backend/build LLVM, le runtime, les en-têtes d’API, les outils CLI, le serveur LSP, le cache et l’ordonnanceur, les suites de tests, la documentation, les scripts d’installation/packaging, la CI et les sources de l’extension VS Code.

## Blocages et risques résiduels

1. Couverture de langage et ABI incomplète; le frontend accepte parfois des programmes que le backend diagnostique ensuite comme non pris en charge.
2. Versions LLVM autres que 23.1.8, hôtes non macOS ARM64, liens croisés et exécution sur les plateformes annoncées non validés.
3. API sémantique générale et index de références workspace incomplets; certaines capacités de l’extension restent partielles ou reposent sur un fallback lexical pour les documents invalides.
4. AST/HIR non réutilisés par le cache; pas de mesure à 100 000 fichiers ni de preuve de latence sur grand workspace.
5. Campagnes sanitizer incomplètes et artefacts `crash-*` de fuzz non triés.
6. Packaging multiplateforme et audit de redistribution/licences inachevés.
7. Benchmarks comparatifs incomplets et effectués sur worktree sale; pas de référence comparable pour plusieurs phases backend ou plusieurs machines.

## Commandes de reproduction

À lancer depuis la racine Vitte avec LLVM 23.1.8 installé et sélectionné. Les commandes suivantes ciblent des contrôles existants; elles ne transforment pas une cible objet croisée en test d’exécution sur cette cible.

```sh
make LLVM_CONFIG=/path/to/llvm-config check
make LLVM_CONFIG=/path/to/llvm-config llvm-verifier-check
make LLVM_CONFIG=/path/to/llvm-config llvm-native-check
make LLVM_CONFIG=/path/to/llvm-config llvm-abi-check
make LLVM_CONFIG=/path/to/llvm-config llvm-target-matrix-check
make LLVM_CONFIG=/path/to/llvm-config llvm-os-matrix-check
make LLVM_CONFIG=/path/to/llvm-config incremental-check
make LLVM_CONFIG=/path/to/llvm-config llvm-incremental-check
make LLVM_CONFIG=/path/to/llvm-config llvm-sanitizer-check
make LLVM_CONFIG=/path/to/llvm-config fuzz-libfuzzer-smoke CC=clang CXX=clang++
make LLVM_CONFIG=/path/to/llvm-config benchmark-industrial \
  BENCH_ARGS='--iterations 101 --warmups 3 --json benchmarks/compiler/results/run.json'
```

Les tests VS Code se reproduisent depuis le dépôt d’extension, après avoir configuré `VITTE_ROOT`, `VITTE_PATH`, `VITTE_COMPILER` et `VITTE_NATIVE_COMPILER` pour le checkout local :

```sh
npm test
```

Pour examiner les mesures déjà rapportées, lire `benchmarks/compiler/results/after-2026-12-30-macos-arm64-objectives.json`, `benchmarks/compiler/results/comparison-2026-12-30-macos-arm64.txt` et `.cache/test-reports/report.md`.

## Conclusion d’acceptation

Le backend LLVM unique et les suites maintenues fonctionnent sur l’hôte local, avec les limites décrites ici. **La migration globale n’est pas terminée au regard des critères 65** : conformité complète, ABI générale, matrices multiplateformes, serveur sémantique complet, validation sanitizer/fuzz, packaging et benchmarks comparatifs restent ouverts.
