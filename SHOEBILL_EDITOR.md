# Shoebill Editor — rapport d’implémentation

## Portée livrée

Cette livraison est un premier éditeur graphique natif exécutable, pas l’IDE professionnel complet décrit dans le cahier des charges. Elle valide les fondations de la phase A et une tranche utilisable de la phase B : fenêtre SDL3, texte affiché, édition au clavier, ouverture par chemin, sauvegarde atomique et bundle macOS local.

Le compilateur, sa grammaire et LLVM ne sont pas modifiés pour Shoebill. L’application et son interface sont écrites en Vitte ; le C est limité à SDL/SDL_ttf/libpng, aux arguments de processus et aux primitives POSIX de documents partagées avec VFD Editor.

## Architecture constatée

- `shoebill-editor/src/main.vit` lance l’application.
- `src/shoebill/application.vitl` contient les arguments, l’état de l’éditeur, les commandes clavier et le dessin de l’interface.
- `src/shoebill/platform/native.vitl` déclare les fonctions FFI de fenêtre, rendu, événements et texte ; `src/shoebill/version.vitl` définit `Shoebill Editor 1.0_12.2026`.
- `native/common/sdl3_bridge.c` adapte SDL3, SDL_ttf et libpng : fenêtre haute densité, événements, dessin 2D, police système, logo PNG et nom du renderer actif.
- `native/common/launcher.c` fournit l’entrée C et initialise les arguments avec le pont partagé de VFD.
- Le texte utilise directement `vfd-editor/src/vfd_editor/core/gap_buffer.vitl` ; aucun deuxième moteur de buffer n’a été créé.
- Le chargement, la sauvegarde atomique, la détection de conflit et Save As réutilisent `vfd-editor/src/platform/native.c`, compilé avec `VFD_DOCUMENT_ONLY` pour exclure le terminal.
- `assets/logo.png` est copié dans les ressources locales du build puis dessiné dans la fenêtre. Aucun nouveau logo n’a été généré.

Sources de production Shoebill : 481 lignes Vitte, 434 lignes C. Ces décomptes excluent tests et moteur VFD partagé ; ils décrivent la taille actuelle, sans cible artificielle de proportion.

## Dépendances et licences

Versions observées avec `pkg-config` sur la machine testée :

| Dépendance | Version | Licence du paquet amont |
| --- | ---: | --- |
| SDL3 | 3.4.22 | zlib |
| SDL3_ttf | 3.2.2 | zlib |
| libpng | 1.6.59 | libpng-2.0 |

Le binaire lie les bibliothèques situées sous `/opt/homebrew/opt/`. Le bundle n’embarque pas ces bibliothèques et dépend donc d’un environnement Homebrew compatible. Les licences et obligations devront être revérifiées pour tout package redistribuable, avec les notices complètes jointes à chaque artefact. Le script ne télécharge pas de dépendances.

La typographie passe par SDL_ttf avec Menlo/SFNSMono sur macOS et quelques polices monospace en repli Linux. Pas de configuration explicite d’HarfBuzz, ligatures, bidi ou police emoji.

## Rendu et compatibilité observée

- SDL3 Renderer 2D ; ce n’est pas l’API SDL GPU et aucun shader applicatif n’est fourni.
- Sur le Mac de validation, la fenêtre a indiqué le renderer SDL `metal`. C’est le backend observé sur cette machine, pas une promesse pour tout Mac ni une mesure de performances. La [documentation SDL GPU](https://wiki.libsdl.org/SDL3/CategoryGPU) distingue l’API GPU bas niveau du [renderer SDL](https://wiki.libsdl.org/SDL3/SDL_RenderPresent), utilisé ici pour l’interface 2D.
- Le test SDL avec le driver vidéo `dummy` a indiqué `software`. Il vérifie le dessin et la file d’événements sans prouver une accélération matérielle.
- Fenêtre redimensionnable, demande HiDPI, mise à l’échelle de police, événement de redimensionnement et chargement du logo PNG sont implémentés.
- Compatibilité testée : macOS 26.7.4, Apple Silicon `arm64`, Apple Clang, bundle `.app` local.
- Intel macOS, Universal 2, autres versions macOS, Linux, Windows et FreeBSD n’ont pas été testés. Aucun support multiplateforme n’est déclaré sur la seule base du code.
- Le code fichier est POSIX ; Windows n’est pas pris en charge. La compilation Linux doit être évaluée séparément avec SDL3, SDL_ttf et libpng de la distribution.

## Fonctions opérationnelles

- Ouvrir un fichier unique donné à `shoebill` ou lancer un nouveau document vide.
- Arguments `--help`, `--version`, `--readonly`, `--line N` et `-- FILE`.
- Saisie de texte, déplacements simples, Home/End, suppression, retour à la ligne avec indentation initiale et tabulation de quatre espaces.
- Numéros de ligne, ligne/colonne, état modifié/sauvegardé et affichage du renderer SDL actif.
- Sauvegarde atomique, préservation du mode du fichier existant et refus de sauvegarder un fichier modifié depuis son chargement, par le code partagé de VFD.
- Save As au clavier : `Cmd/Ctrl+Shift+S`, saisir le chemin, puis Return. Une cible existante est refusée.
- Fermeture avec modifications : la première demande avertit, la suivante abandonne.
- Test manuel de l’interface : ouverture de `/tmp/shoebill-window-smoke.vit`, saisie de `X`, affichage de `Modified`, `Cmd+S`, affichage de `Saved atomically`, puis vérification du contenu sur disque commençant par `X#import <io>`.
- Le rendu redessine toute la fenêtre à chaque événement et crée une surface/texture temporaire par ligne de texte. Aucun benchmark de latence, mémoire, démarrage ou fréquence d’images n’a été réalisé.

## Validation effectuée

- `./shoebill-editor/build.sh` : succès, binaire et bundle macOS créés.
- `plutil -lint 'shoebill-editor/build/Shoebill Editor.app/Contents/Info.plist'` : OK.
- `./shoebill-editor/tests/run.sh` : succès ; gap buffer, CLI, renderer SDL logiciel, logo/texte/rectangle, événement Quit, chargement/insertion/sauvegarde, chemins Unicode, Save As et refus d’écraser une cible existante.
- Bundle `.app` ouvert sur macOS et inspecté avec une capture réelle ; les textes débordants détectés au premier rendu ont été bornés et l’aide déplacée sous la zone de texte.
- Saisie puis sauvegarde réelles effectuées dans la fenêtre et contenu relu sur disque.
- `./vfd-editor/build.sh` et `./vfd-editor/tests/run.sh` : succès, dont PTY, sauvegarde, mode fichier, lecture seule, abandon, restauration après signal, filtrage de séquences terminal, création et conflit externe.
- `sh tests/cli/run .bin/vittec` : succès.
- `clang -DVFD_DOCUMENT_ONLY -Wall -Wextra -Werror -I rt -c vfd-editor/src/platform/native.c -o /tmp/vfd-document.o` : succès.

Ces tests couvrent le prototype et quelques chemins critiques, pas toutes les fonctionnalités du cahier des charges.

## Fonctionnalités restant à implémenter

### Éditeur et documents

- Le gap buffer partagé est à capacité fixe de 1 MiB ; pas de stockage dynamique, les plus gros fichiers sont refusés.
- Pas d’undo/redo, sélections, curseurs multiples, remplacement, recherche, édition rectangulaire, encodages configurables, récupération après crash ou restauration de session.
- Le stockage est en octets UTF-8. Les déplacements partagés respectent plusieurs frontières de points de code, mais colonnes, tabulations, graphemes et glyphes de largeur variable ne sont pas modélisés. Unicode complexe, bidi, IME et emoji restent à valider.
- Pas de dialogue natif Ouvrir/Enregistrer : l’ouverture se fait par argument, Save As par saisie de chemin dans la fenêtre.
- Un document et une fenêtre par processus ; pas de workspace, explorateur, onglets, vues séparées, glisser-déposer ni surveillance de projet.

### IDE et services

- Pas de coloration syntaxique ni Tree-sitter.
- Pas de LSP, DAP, Git, terminal, extensions, paramètres TOML, historique local ou SQLite.
- Pas de complétion, navigation symbolique, diagnostics visuels, formatage à la demande ou interface graphique des commandes Vitte.
- Pas de thèmes configurables ; seule l’apparence sombre intégrée est disponible.
- Les widgets SDL personnalisés n’exposent pas de modèle NSAccessibility et VoiceOver n’a pas été testé.
- Pas de journal applicatif ; les erreurs de rendu ne sont pas toutes remontées dans l’interface.

### Plateformes et distribution

- Build local `.app` uniquement ; pas de `.pkg`, DMG, archive portable, désinstallateur Shoebill ou installateurs Linux/Windows/FreeBSD.
- Pas d’icône `.icns`/`.ico`, association de fichiers, menu natif complet, notarisation, signature ou Universal 2.
- Le `.app` n’est pas autonome : ses chemins de chargement actuels pointent sur Homebrew. Avant toute redistribution, il faut définir l’empaquetage des dylibs, les install names/rpaths, joindre les notices, signer et valider un véritable artefact.
- Pas de workflow CI spécifique Shoebill ni de build exécuté sur une autre plateforme.

## Fichiers concernés

- `shoebill-editor/build.sh`, `README.md`
- `native/common/launcher.c`, `native/common/sdl3_bridge.c`
- `src/main.vit`, `src/shoebill/application.vitl`, `src/shoebill/platform/native.vitl`, `src/shoebill/version.vitl`
- `tests/core.vit`, `tests/document.vit`, `tests/launcher.c`, `tests/native_smoke.c`, `tests/run.sh`
- `vfd-editor/build.sh`, `vfd-editor/src/platform/arguments.c`, `launcher.c`, `native.c`, `vfd-editor/src/vfd_editor/platform/native.vitl`
- `.gitignore`

Les sorties de `shoebill-editor/build/` ne sont pas suivies par Git.
