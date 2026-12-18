---
layout: default
title: Utiliser vitte-fmt
permalink: /tools/formatter/usage/
---

# Utilisation

```sh
vitte fmt main.vit
vitte fmt src/
vitte fmt --all
vitte fmt --check
vitte fmt --diff main.vit
cat main.vit | vitte fmt --stdin --path main.vit
vitte-fmt --stdout main.vit
```

La commande `vitte fmt` délègue au même exécutable C que `vitte-fmt`. Les
fichiers `.vit` et `.vitl` sont acceptés. En l’absence de chemin, le
répertoire courant est parcouru. Les caches, dépendances téléchargées et
répertoires générés connus sont exclus; les liens symboliques ne sont pas
suivis.

Codes de sortie : 0 succès; 1 différences en mode `--check`; 2 erreur d’accès
ou interne; 3 source invalide; 4 vérification de sûreté refusée. `--diff` et
`--stdout` ne modifient pas le fichier source. Le texte formaté de stdin sort
sur stdout et les diagnostics sur stderr.
