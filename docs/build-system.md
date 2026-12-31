---
title: Système de build
description: Build Make principal, configuration LLVM, CMake développeur, installation et validation.
permalink: /build-system/
section: Implementation
section_url: /compiler/
---

# Système de build

## Interface principale

GNU Make reste le chemin de référence pour construire, vérifier, installer et
désinstaller le compilateur. `make` produit les outils Vitte, `libvitte` et les
artefacts de test utilisés par les cibles de vérification. Les configurations
`configs/*.mk` décrivent l'hôte qui exécute le compilateur; elles ne définissent
pas une cible de compilation croisée.

CMake est conservé comme chemin de développement pour `vittec` uniquement. Il
ne remplace pas les cibles Make de test, d'installation complète, de libvitte,
de packaging ou de diagnostics. Les deux définitions partagent le validateur
LLVM `scripts/llvm_toolchain.py`, mais n'ont pas la même couverture de produits.
Ninja peut être choisi avec `cmake -G Ninja`; il exécute le graphe CMake et ne
constitue pas un troisième système de build.

`pkg-config` n'est pas nécessaire pour LLVM : les configurations officielles
`llvm-config` et `LLVMConfig.cmake` fournissent les composants, options de lien
et chemins de bibliothèques nécessaires. Aucun téléchargement LLVM n'est fait
pendant la configuration.

## LLVM

Le validateur partagé vérifie la version minimale, la version exacte
facultative, les composants requis, les cibles LLVM de l'hôte, les en-têtes C
et C++, et la compilation de déclarations de l'API C utilisées. Il détecte
aussi les composants optionnels BitReader, Linker, Object et ORC LLJIT.
`LLVM_DIR` et `llvm-config --cmakedir` doivent désigner la même installation
dans une configuration CMake.

Avec Make :

```sh
cp configs/macos.mk config.mk # ou configs/linux.mk
make LLVM_CONFIG=/chemin/vers/llvm-config
make LLVM_LINK_MODE=shared    # ou static
```

Avec CMake :

```sh
cmake -S . -B build -G Ninja \
  -DVITTE_LLVM_CONFIG=/chemin/vers/llvm-config \
  -DVITTE_LLVM_LINK_MODE=shared
cmake --build build --parallel
```

Les variables CMake de sélection sont `VITTE_LLVM_CONFIG`, `LLVM_DIR`,
`CMAKE_PREFIX_PATH`, `VITTE_LLVM_MIN_VERSION`, `VITTE_LLVM_VERSION`,
`VITTE_LLVM_LINK_MODE` et `VITTE_LLVM_JIT`. Avec Make, leurs noms sont
`LLVM_CONFIG`, `LLVM_DIR`, `CMAKE_PREFIX_PATH`, `LLVM_MIN_VERSION`,
`LLVM_VERSION`, `LLVM_LINK_MODE` et `LLVM_JIT`. `LLVM_JIT=auto` active ORC
seulement lorsqu'il est disponible; `on` exige ORC et `off` compile AOT sans
JIT.

Le mode partagé lie le compilateur à la bibliothèque LLVM partagée. Le mode
statique lie les composants LLVM disponibles et peut embarquer une partie de
leurs dépendances système. Ce réglage concerne LLVM; il ne choisit pas entre
exécutable Vitte statique et dynamique. Make produit les formes statique et
dynamique de libvitte lorsqu'elles sont disponibles sur l'hôte. CMake ne
construit pas libvitte.

## Profils, sanitizers et installation

CMake suit les configurations standard `Debug`, `Release`, `RelWithDebInfo`
et `MinSizeRel`; sans configuration donnée, il choisit `Debug`. Pour un
générateur multi-configuration, passer `--config Debug` ou `--config Release`
à `cmake --build`. Make utilise les options de `configs/*.mk` et accepte les
remplacements `CFLAGS`, `LDFLAGS` et `LIBS`.

`VITTE_COMPILER_SANITIZER` accepte `none`, `address`, `undefined`, `leak`,
`thread` ou `memory` dans Make comme dans CMake. Il instrumente le compilateur
Vitte lui-même. La configuration compile et démarre un petit programme en C
et C++ pour vérifier les runtimes locaux; elle échoue si le compilateur ou le
runtime manque. Cette vérification d'exécution n'est pas possible dans les
configurations CMake cross-compilées et le mode sanitizer y est refusé.
L'instrumentation des programmes Vitte générés reste une option séparée du
compilateur et ne découle pas de ce réglage.

`make install` et `make uninstall` sont les interfaces d'installation
complète. `PREFIX`, `BINDIR` et `DESTDIR` contrôlent leur destination. CMake
fournit une compilation développeur de `vittec`, pas un installateur complet
ou un manifeste de désinstallation. Les packages de distribution doivent
continuer à utiliser les scripts et recettes de packaging documentés plutôt
que d'assembler une installation CMake partielle.

## Toolchains et compilation croisée

Les builds CMake acceptent le mécanisme standard `CMAKE_TOOLCHAIN_FILE` et
Make accepte les compilateurs, assembleurs, linkers et options via ses
variables habituelles. La sélection LLVM doit néanmoins correspondre à la
plateforme du binaire `vittec` construit. Un backend LLVM listé ne prouve pas
que le runtime, l'ABI, le linker ou le SDK de cette cible sont pris en charge.
La compilation croisée complète n'est annoncée que pour les combinaisons
validées dans la documentation de plateforme. Les sanitizers CMake sont
désactivés en cross-build parce que leur runtime doit pouvoir démarrer durant
la vérification de configuration.

## Nettoyage

Le dépôt contient des objets et rapports de build suivis par Git. Ils ne sont
pas supprimés par `make clean`, afin de préserver les fichiers suivis et leurs
modifications locales. Les caches non suivis sous le dossier de cache et les
sorties non suivies sous `.bin` peuvent être supprimés par cette commande.
Pour une construction expérimentale, utiliser un dossier CMake dédié (`-B
build/<profil>`) et le supprimer explicitement lorsqu'il n'est plus utile.
