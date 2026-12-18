---
layout: default
title: Formateur Vitte
permalink: /tools/formatter/
---

# Formater le code Vitte

Le formateur natif `vitte-fmt` applique un style Vitte homogène et vérifie le
résultat avec le lexer et le parseur du compilateur. Il conserve les
commentaires, les littéraux et les tokens; les fichiers syntaxiquement
invalides ne sont pas modifiés.

## Utilisation

```sh
vitte fmt main.vit
vitte fmt src/
vitte fmt --check --all
vitte fmt --diff main.vit
cat main.vit | vitte fmt --stdin --path main.vit
```

`vitte fmt` et `vitte-fmt` appellent le même moteur C. `--check` retourne 1 si
un fichier demande une mise en forme. `--diff` affiche une proposition sans
l’appliquer. Les répertoires générés et caches usuels sont ignorés pendant la
recherche récursive.

## Règles

Le style utilise quatre espaces par niveau, des espaces autour des opérateurs
binaires, un espace après virgule et deux-points, des fins de ligne
préservées, au plus deux lignes vides consécutives et une nouvelle ligne
finale. Les imports gardent leur chemin et leur ordre. Les commentaires,
chaînes et représentations numériques restent copiés depuis la source.

Consultez le [guide de style](/tools/formatter/style-guide/) et la [fiche technique](/tools/formatter/technical/)
pour les règles détaillées, les tests et les limites de plateforme.

## Installation et documentation

- [Installer le formateur](/tools/formatter/installation/)
- [Utiliser la CLI](/tools/formatter/usage/)
- [Configuration et exclusions](/tools/formatter/configuration/)
- [CI](/tools/formatter/ci/)
- [Résoudre un problème](/tools/formatter/troubleshooting/)

Le moteur du formateur est POSIX. Dans cette validation, seul macOS arm64 a
été compilé et exécuté; Linux reste non vérifié et Windows natif n’est pas pris
en charge. Aucun binaire autonome ni somme SHA-256 de release n’est publié.
