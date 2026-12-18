---
layout: default
title: Configuration du formateur
permalink: /tools/formatter/configuration/
---

# Configuration

Le style officiel est fixe : quatre espaces par niveau, espaces autour des
opérateurs binaires, conservation des fins de ligne et au plus deux lignes
vides consécutives. Aucun fichier TOML ou `.vittefmtignore` n’est lu.

La largeur de ligne de 100 caractères est une cible éditoriale uniquement; le
moteur ne replie pas encore les expressions. Il ne propose pas de conversion
LF/CRLF configurable. `--path` permet de nommer la source virtuelle formatée
depuis stdin.
