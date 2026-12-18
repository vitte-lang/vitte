---
layout: default
title: Installation de vitte-fmt
permalink: /tools/formatter/installation/
---

# Installation

Depuis le dépôt Vitte, compilez le compilateur, le serveur LSP et le formateur :

```sh
make all
```

La cible `make install` installe `vitte-fmt` dans le même répertoire `bin/`
que `vitte` et `vittec`, puis installe le rapport et le guide de style. Vérifiez
l’installation avec `vitte-fmt --version` et `vitte fmt --help`.

L’installateur macOS et l’installateur Linux s’appuient sur les sorties Make.
Ils n’ont été vérifiés ici que sur macOS arm64; l’installation Linux n’est pas
validée dans cet environnement. Windows natif n’est pas compatible avec le
moteur POSIX actuel. Aucun binaire autonome ni somme SHA-256 de release n’est
publié.
