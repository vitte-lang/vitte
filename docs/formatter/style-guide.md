---
layout: default
title: Style du code Vitte
permalink: /tools/formatter/style-guide/
---

# Style du code Vitte

- Indentez chaque niveau de bloc avec quatre espaces.
- Écrivez un espace de chaque côté des opérateurs binaires et des affectations.
- N’ajoutez pas d’espace avant les virgules, les deux-points, les délimiteurs
  fermants ou le suffixe nullable `?`.
- Écrivez un espace après une virgule et après le deux-points d’un type.
- Conservez les parenthèses et l’ordre des imports, des champs et des éléments.
- Gardez une ligne vide au maximum doublée et retirez les espaces en fin de
  ligne.
- Utilisez UTF-8. Le formateur préserve LF, CRLF et CR, et accepte le BOM UTF-8.

Exemple :

```vitte
proc add(left:i32,right:i32)->i32
  return left+right
```

devient :

```vitte
proc add(left: i32, right: i32) -> i32
    return left + right
```

Le formateur ne choisit pas les types, ne supprime pas les imports, ne
réordonne pas les déclarations et ne crée pas de retours à la ligne dans les
expressions.
