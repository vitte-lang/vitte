---
layout: default
title: Dépannage du formateur
permalink: /tools/formatter/troubleshooting/
---

# Dépannage

- **Source invalide (code 3)** : le diagnostic du lexer ou parser est affiché
  sur stderr. Corrigez la syntaxe avant de reformater; le fichier reste intact.
- **Vérification refusée (code 4)** : le moteur a détecté une différence de
  tokens ou de layout. Il ne remplace pas le fichier.
- **Erreur d’accès (code 2)** : vérifiez les permissions et que le chemin
  désigne un fichier `.vit`/`.vitl` ordinaire.
- **Binaire absent** : compilez avec `make all` ou installez Vitte. La commande
  `vitte fmt` recherche le binaire associé ou `vitte-fmt` dans PATH.
- **Encodage** : le moteur prend en charge UTF-8 et BOM UTF-8; il refuse les
  séquences UTF-8 invalides. Il conserve LF, CRLF et CR.
