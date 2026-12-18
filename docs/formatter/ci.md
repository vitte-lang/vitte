---
layout: default
title: Vérifier le formatage en CI
permalink: /tools/formatter/ci/
---

# Intégration continue

Vérifiez les fichiers sans les modifier :

```sh
vitte fmt --check
```

Le code de sortie 1 indique qu’un ou plusieurs fichiers nécessitent un
formatage. Les sources invalides retournent 3 et les erreurs d’accès ou
internes retournent 2. Pour limiter le contrôle à un sous-répertoire, passez
son chemin, par exemple `vitte fmt --check src/`.
