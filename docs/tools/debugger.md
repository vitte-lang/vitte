---
title: Débogueur natif de Vitte
layout: guide
permalink: /tools/debugger/
section: Outils
lead: "État vérifié du débogueur natif, de LLDB DAP et des formats de symboles Vitte."
description: "Commandes, plateformes testées, dépendances et limitations du débogueur Vitte."
summary: Consulter les commandes du débogueur Vitte, les plateformes validées et les limitations actuelles.
keywords: Vitte débogueur debugger DWARF GDB LLDB DAP
---

## Construire et démarrer

Le checkout courant porte la version `{{ site.vitte_version }}`. Aucun binaire
de release ni fichier de sommes n'est publié à cette version dans cette
étape.

Depuis un checkout du dépôt, construisez les outils puis un exécutable avec
informations de lignes et de procédures :

```sh
make all
./.bin/vitte build -g1 main.vit
./.bin/vitte debug ./build/main
```

Le niveau `-g1` est le seul niveau de débogage émis actuellement. Les niveaux
`-g2` et `-g3` sont rejetés, car les informations de types et d'emplacements de
variables ne sont pas générées.

Pour un client compatible DAP, construisez d'abord le programme puis démarrez
l'adaptateur LLDB installé localement :

```sh
./.bin/vitte debug --dap
```

`vitte-dbg` transmet le protocole à `lldb-dap` fourni séparément par LLDB/Xcode.
Il ne télécharge pas LLDB. La commande DAP n'accepte pas un fichier source
comme cible; indiquez l'exécutable construit dans la requête `launch` du
client.

## Compatibilité démontrée

| Cible | Preuve disponible |
| --- | --- |
| macOS ARM64 | Compilation native, LLDB arrête un programme Vitte sur une ligne source et produit une pile d'appels. LLDB DAP a lancé un exécutable, vérifié le point d'arrêt source et retourné la frame `add`. |
| Debian 13 ARM64 | Construction ELF dans un conteneur, exécution du programme, décodage de la CU et de la table de lignes par GNU `readelf`, point d'arrêt GDB sur la ligne de `add` et pile `add` → `main`. |
| Linux x86_64, macOS x86_64, FreeBSD, Windows et autres architectures | Non validés dans cette étape. |

Ces essais ne prouvent pas l'inspection des variables Vitte. Les variables
locales, paramètres, types, pointeurs typés et expressions restent indisponibles
comme valeurs Vitte. LLDB ou GDB peuvent exposer leurs propres informations
natives, mais Vitte n'émet pas les DIE et emplacements nécessaires pour
garantir la correspondance avec ces variables.

Le dépôt ne fournit pas encore d'artefact autonome de release pour le
débogueur. Aucun téléchargement ni somme SHA-256 n'est publié sur cette page.
Pour l'audit détaillé, les tests et les limitations, consultez
[`DEBUGGER_SYSTEM.md`](https://github.com/vitte-lang/vitte-core/blob/main/DEBUGGER_SYSTEM.md)
et la [documentation DAP]({{ '/debugger/dap/' | relative_url }}).
