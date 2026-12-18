---
layout: default
title: Architecture et compatibilité
permalink: /tools/formatter/technical/
---

# Architecture et compatibilité

## Moteur

`vitte-fmt` est écrit en C et partage le lexer et le parser de Vitte. Il copie
les octets des tokens, des commentaires, des chaînes et des nombres depuis la
source. Il normalise l’indentation, l’espacement des opérateurs et des
séparateurs, et les imports sans réordonner leurs chemins.

Avant d’écrire, le moteur parse la source et le résultat. Il compare les
tokens significatifs, leur texte brut, les chemins d’import et la séquence de
layout `NEWLINE`/`INDENT`/`DEDENT`. Le remplacement est atomique, conserve les
bits de mode et refuse une source qui a changé entre la lecture et l’écriture.

Cette validation confirme l’équivalence lexicale et du layout pour le parser
actuel; elle ne constitue pas une preuve formelle de toutes les propriétés
sémantiques. La suite compile et exécute aussi les versions avant/après d’un
programme minimal avec QBE, sans couvrir tous les programmes possibles.

## Limites

- Aucune option de largeur, configuration TOML, normalisation LF/CRLF,
  `.vittefmtignore`, formatage partiel ou formatage à la frappe.
- Les ACL, attributs étendus et propriétaires ne sont pas conservés lors d’un
  remplacement atomique.
- Les sources invalides restent intactes; le formatage partiel n’est pas
  fourni.

## Compatibilité mesurée

| Plateforme | État |
| --- | --- |
| macOS arm64 | Compilée et testée localement. |
| macOS x86_64 | Code POSIX prévu, non testé. |
| Linux x86_64 / ARM64 | Code POSIX prévu, aucun build testé. |
| Windows natif | Incompatible avec cette implémentation POSIX (`fork`, `pipe`, `mkstemp`, `lstat`). |
| WSL2 | Non testé; ce serait l’exécutable Linux, pas un formatage natif Windows. |
| FreeBSD | Non testé. |

Le rapport du dépôt contient les résultats détaillés, les mesures et la liste
des fichiers concernés.
