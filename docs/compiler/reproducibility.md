---
title: Reproductibilité des builds
description: Empreintes, ordre stable, archives déterministes et variations restantes.
permalink: /compiler/reproducibility/
section: Implementation
section_url: /compiler/
---

# Reproductibilité

Une compilation est reproductible si, avec les mêmes sources, options, cible,
compilateur et dépendances, elle produit les mêmes octets. L’égalité des
fichiers ne garantit pas à elle seule une exécution identique sur un autre
système: l’ABI, le runtime, le linker, le SDK et les bibliothèques restent des
entrées du résultat.

## Ordre stable

Les modules découverts dans un paquet sont triés par nom avant leur ajout au
graphe. L’ordre des fichiers racine et des imports écrits par le programme reste
celui de la source, car il fait partie de la résolution et de l’ordre de
construction. Les objets sont reliés dans l’ordre du graphe source. Les tâches
parallèles publient leurs résultats et diagnostics selon cet ordre, même si
leur exécution se termine dans un ordre différent.

Les diagnostics sont émis selon le parcours déterministe du frontend et des
modules. JSON et JSONL conservent cet ordre. Les identifiants sémantiques
reposent sur des clés canoniques; certains indices compacts HIR peuvent changer
si une déclaration antérieure est insérée. Voir les garanties détaillées des
[identifiants sémantiques]({{ '/architecture/semantic-identifiers/' | relative_url }}).

## Empreintes et caches

Les empreintes de requêtes et de contenus du cache emploient SHA-256 avec des
champs encadrés par leur longueur. Elles couvrent le contenu source, les
identités de nœuds, la configuration et les dépendances. Les arêtes de
dépendance sont ordonnées par identité stable. Les objets et le bitcode sont
vérifiés comme des octets exacts avant réutilisation.

Les tampons de construction Make sont calculés par
[`scripts/build_fingerprint.py`](https://github.com/vitte-lang/vitte/blob/main/scripts/build_fingerprint.py). Ils
incluent le contenu des sources C et des en-têtes ainsi que les options et les
versions rapportées par les compilateurs C/C++ et `llvm-config`. Les caches de
modules restent isolés par identité de projet. Leurs dates d’accès servent à
l’éviction LRU; elles ne font pas partie des empreintes de contenu.
Les tampons Make sont publiés par renommage atomique de fichiers temporaires
uniques afin que deux constructions concurrentes ne partagent pas le même
fichier intermédiaire.

Les modules de dépendances Vitte doivent être verrouillés par version et
empreinte d’archive. La version exacte de LLVM peut être fixée par
`LLVM_VERSION` dans Make ou `VITTE_LLVM_VERSION` dans CMake. Pour une
reproduction hors de la machine courante, fixez aussi CC, CXX, AR, le linker,
le SDK, le sysroot, le runtime, la cible et toutes les options. Les noms et
versions des linkers et SDK externes ne sont pas tous détectés par les clés du
cache; leur contrôle reste à la configuration de la construction.

## Chemins et temps

Le VFS canonicalise les URI de fichiers, les chemins absolus, les composants
`..` et les liens symboliques existants. Les imports de modules passent par
cette normalisation. Les chemins fournis à la compilation racine et les chemins
de sortie restent toutefois des entrées observables: le cache de projet
contient l’identité du fichier racine et n’est pas partagé automatiquement
entre deux clones placés dans des répertoires différents. La forme des chemins
dans les diagnostics peut donc différer selon l’option `-M`, le chemin transmis
et les liens symboliques utilisés.

Les archives statiques produites par le backend LLVM ont leurs champs de date,
d’UID et de GID à zéro: LLVM `ar` reçoit le mode déterministe, et l’archiver
Apple reçoit `ZERO_AR_DATE=1`. Le `libvitte.a` construit par Make suit la même
règle. Les dates d’accès des caches et les dates système des fichiers de
sortie ne sont pas normalisées; elles ne sont pas incluses dans le contenu
comparé.

## Vérification

```sh
make llvm-repro-check LLVM_CONFIG=/path/to/llvm-config
make llvm-incremental-check LLVM_CONFIG=/path/to/llvm-config
```

Le premier contrôle compare objets et archives entre deux répertoires de
sortie propres, vérifie les métadonnées des archives, puis reconstruit les
binaires liés et leurs bundles dSYM au même chemin avec le cache persistant
désactivé. Il compare aussi les diagnostics JSON depuis deux répertoires de
travail avec les mêmes chemins sources.

Sur macOS, les objets et archives de la fixture sont identiques entre
répertoires. Les exécutables, bibliothèques dynamiques et dSYM sont vérifiés à
chemin fixe. Des chemins de sortie différents peuvent changer des chemins
d’objets enregistrés dans le Mach-O de debug; le UUID du linker, calculé sur le
contenu lié, et la signature dépendante changent alors également. Le test ne
masque pas cette différence en prétendant que ces fichiers sont égaux.

## Sources résiduelles de variation

- Les chemins absolus des sources, caches, objets, SDK et runtimes peuvent être
  intégrés par les outils natifs, particulièrement dans les informations de
  debug et les bundles dSYM.
- Un linker, un compilateur C, un SDK ou un runtime différent peut changer les
  artefacts même si LLVM et les sources Vitte sont identiques.
- `-march=native`, les profils PGO, les variables d’environnement et les
  bibliothèques trouvées sur le système rendent le résultat propre à l’hôte.
- Les sources C externes contenant `__DATE__`, `__TIME__` ou des appels qui
  incorporent l’heure peuvent produire des octets différents. Vitte ne fixe
  pas globalement `SOURCE_DATE_EPOCH` pour tous les compilateurs et linkers.
- Les diagnostics d’échec d’outils externes peuvent contenir un chemin
  temporaire, une version locale ou un texte `strerror` propre au système et à
  la locale. Pour comparer des diagnostics, gardez les chemins identiques,
  utilisez JSON, et fixez `LC_ALL=C` et `NO_COLOR=1`.
- Les UUID et signatures des exécutables Apple dépendent du contenu Mach-O et
  de ses chemins de debug. Ils sont reproductibles au chemin de sortie fixe
  mesuré, mais pas garantis identiques entre deux arbres de sortie différents.

Ces limites sont des résultats à vérifier par plateforme et par version
d’outils. Une réussite de `llvm-repro-check` ne constitue pas une preuve de
reproductibilité sur des toolchains ou architectures qu’il n’a pas testées.
