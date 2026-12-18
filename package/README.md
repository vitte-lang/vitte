# Packages Vitte

Les modules standard `.vitl` sont rangés ici, un sous-répertoire par chemin d’import. `#import <core>` ou `#import <io>` agrège automatiquement les déclarations des fichiers `.vitl` immédiats du package; `#import <io/reader>` charge un module spécialisé. Aucun fichier d’initialisation ni nom de package codé en dur dans le compilateur n’est nécessaire.

Cette bibliothèque reste partielle. L’API, les contrats d’erreur, les dépendances natives, les limites de l’IO et les résultats des tests sont documentés dans [`io/README.md`](io/README.md). L’inventaire complet des sources est dans [`STDLIB.md`](../STDLIB.md). Les packages absents de l’inventaire ne sont pas implémentés.
