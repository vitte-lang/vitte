# VFD Editor — état technique

Version affichée : `1.0_12.2026`, alignée sur la version du dépôt. Le projet est
un prototype TUI utilisable pour éditer et sauvegarder un fichier local. Il ne
constitue pas encore l’éditeur professionnel complet décrit dans le cahier des
charges.

## Architecture réalisée

| Fichier | Responsabilité |
|---|---|
| `vfd-editor/src/vfd_editor/application.vitl` | Options, ouverture, boucle d’événements, édition, confirmations, sauvegarde |
| `vfd-editor/src/vfd_editor/core/gap_buffer.vitl` | Buffer gap fixe, curseur, navigation, insertion et suppression |
| `vfd-editor/src/vfd_editor/terminal/screen.vitl` | Rendu TUI, lignes, statut, défilement vertical |
| `vfd-editor/src/vfd_editor/platform/native.vitl` | Déclarations FFI vers les primitives POSIX |
| `vfd-editor/src/platform/native.c` | termios, poll, signaux, affichage terminal, chargement et sauvegarde atomique |
| `vfd-editor/src/platform/launcher.c` | `main`, accès contrôlé à `argv` et code de sortie |
| `vfd-editor/src/main.vit` | Point d’entrée Vitte exporté `editor_entry` |

Le moteur de texte `gap_buffer.vitl` ne dépend pas du terminal. L’application et
le rendu restent séparés en modules Vitte. Le pont C reste important car le
compilateur/runtime actuel ne fournit ni mode brut POSIX, ni accès à `argv`, ni
API de fichiers suffisante pour cette application.

Le buffer est statique et limité à 1 Mio par document. Les opérations de curseur
et d’insertion sont implémentées en Vitte, sans moteur simulé ni appel caché à
un autre langage.

## Fonctions vérifiées

- Ouverture d’un fichier régulier existant, et démarrage sur un fichier absent.
- Refus des fichiers non réguliers et des fichiers dépassant 1 Mio.
- Refus des liens symboliques finaux, testé séparément.
- Édition dans un buffer gap : insertion d’octets, déplacement horizontal et
  vertical, début/fin de ligne, suppression avant/après le curseur.
- Suppression d’un caractère UTF-8 multioctet lorsque les octets forment une
  séquence valide attendue par les règles simples du buffer.
- Indentation automatique basée sur les espaces ou tabulations avant le curseur.
- Rendu du numéro de ligne, d’un statut, du nom de fichier et du curseur.
- Sauvegarde temporaire adjacente, `fsync`, puis `rename` atomique; le mode du
  fichier existant est conservé. L’ouverture refuse aussi les liens symboliques
  comme fichier final.
- Détection d’une modification externe par identité de fichier, taille et
  horodatage haute résolution; le test confirme qu’une modification détectée
  n’est pas écrasée.
- Refus clair de l’édition interactive lorsque stdin ou stdout n’est pas un TTY.
- Filtrage des octets ASCII de contrôle dans le texte et le chemin affichés afin
  qu’un fichier ne puisse pas envoyer directement une séquence ANSI au terminal.
- Arguments `--help`, `--version`, `--readonly`, `--line N`, `--no-config`,
  `--no-lsp` et `--` traités. `--theme` et `--config` signalent explicitement
  qu’ils ne sont pas implémentés; les options inconnues sont rejetées.

## Commandes et raccourcis

```text
vfd-e [--readonly] [--line N] [--no-config] [--no-lsp] [--] [FILE]
vfd-e --help
vfd-e --version
```

| Touche | Action |
|---|---|
| `Ctrl-S` | Enregistrer le fichier nommé |
| `Ctrl-Q` | Quitter; deux pressions confirment l’abandon des changements |
| Flèches | Déplacer le curseur |
| `Home` / `End` | Début / fin de ligne |
| `Backspace` / `Delete` | Supprimer avant / après le curseur |
| `Enter` | Nouvelle ligne avec indentation reprise |
| `Tab` | Insérer quatre espaces |

Le nouveau document sans chemin ne peut pas encore être enregistré : la boîte
« Save As » n’est pas implémentée. Le mode lecture seule bloque les opérations
de modification et d’enregistrement.

## Dépendances natives et proportion de code

- Vitte (`vittec`), QBE, Make et un compilateur C hôte (Apple Clang testé).
- POSIX `termios`, `poll`, `ioctl`, signaux, `open`, `read`, `write`, `fsync`,
  `rename`, `mkstemp`, `stat` et `unistd`.
- `expect` est facultatif; il est requis seulement pour le test d’interaction
  automatisé. Le testeur vérifie son absence et saute alors la partie PTY.
- Aucune dépendance à Shoebill, Python, Rust, JavaScript ou Electron dans
  l’application.

Comptage brut des lignes des modules exécutables actuels (les déclarations FFI
sont comptées comme Vitte, tests et documentation exclus) : 593 lignes Vitte et
530 lignes C, soit environ **53 % Vitte / 47 % C**. Ce ratio dépend du
comptage des lignes et ne mesure ni la couverture fonctionnelle ni la quantité
de logique métier.

## Compatibilité prouvée

| Plateforme | État | Preuve |
|---|---|---|
| macOS 26.7.4 Apple Silicon (arm64), Darwin 25.6.0 | Testée localement | Build natif, exécution CLI et édition/sauvegarde PTY réussis |
| macOS Intel (x86_64) | Non testée | Aucun build ou exécution sur machine Intel dans cette session |
| Linux x86_64 / ARM64 | Non testée | Le pont est POSIX, mais aucune compilation/exécution Linux réalisée |
| Windows natif | Incompatible en l’état | Le pont dépend de termios, poll, ioctl et des appels POSIX |
| Windows via WSL2 | Non testée | Pas d’intégration WSL ni de test réalisé |

QBE et le pilote de build du dépôt savent produire le binaire macOS testé. Cette
preuve ne certifie pas les autres couples OS/architecture. Aucun installateur,
paquet portable ou publication sur `vitte-lang.org` n’a été généré.

## Tests réalisés

Commande de build :

```sh
./vfd-editor/build.sh
```

Résultat : compilation Vitte, génération QBE, assemblage et édition de liens
réussis sur l’hôte macOS Apple Silicon.

Commande de validation :

```sh
./vfd-editor/tests/run.sh
```

Résultat observé :

- `vfd-editor-core-ok` — buffer vide, bornes, insertion, déplacement,
  suppression, navigation multi-ligne et séquence UTF-8.
- `vfd-editor-pty-save-ok` — insertion, `Ctrl-S`, `Ctrl-Q` et fichier dont le
  chemin contient espaces et accents.
- `vfd-editor-mode-preserved-ok` — permission POSIX `0600` conservée par une
  sauvegarde atomique.
- `vfd-editor-terminal-control-filter-ok` — séquence ANSI fournie dans un
  fichier remplacée par un point au rendu.
- `vfd-editor-readonly-ok`, `vfd-editor-unsaved-confirmation-ok` et
  `vfd-editor-new-file-ok` — lecture seule, abandon confirmé et création d’un
  fichier nommé neuf.
- `vfd-editor-save-conflict-ok` — modification externe détectée et préservée.
- `vfd-editor-signal-restore-ok` — `SIGTERM` restaure l’écran alternatif avant
  la sortie.
- `vfd-editor-cli-ok` — aide, version, option inconnue, ligne invalide,
  répertoire et lien symbolique refusés, limite de 1 Mio et refus hors terminal.
- Compilation séparée des deux sources C avec `clang -Wall -Wextra -Werror` :
  réussie.

Aucune mesure de performance n’a été faite. Les tests ne couvrent pas encore
`SIGINT`, `SIGHUP`, le redimensionnement, les pannes de disque ou la récupération
après crash.

## Limitations restantes

- Pas d’historique Undo/Redo, sélection, presse-papiers, recherche ou
  remplacement.
- Pas d’onglets, de documents multiples, d’explorateur, de palette, de
  coloration syntaxique, de thèmes, de diagnostics, d’intégration LSP ou Git.
- Pas de configuration persistante, de session, de sauvegardes de récupération,
  de lancement de programme ni de gestion de projet.
- Pas de souris, de défilement horizontal, de rendu différentiel ni de détection
  avancée des capacités du terminal. L’écran entier est redessiné à chaque
  événement.
- Les déplacements et colonnes sont comptés en octets, pas en graphèmes ou en
  cellules terminal; les caractères à largeur double désalignent le curseur.
  Le fichier est conservé en octets et les lignes CRLF sont affichées en
  ignorant CR, mais l’édition/validation générale d’encodages n’est pas faite.
- Les suites UTF-8 mal formées ne sont pas validées; le contrôle de déplacement
  suppose des octets UTF-8 plausibles.
- Limite fixe de 1 Mio, pas de buffer dynamique, piece table ou rope. Le gap
  buffer n’a pas été comparé aux autres structures par benchmark.
- La détection de conflit n’est pas verrouillée contre une course entre le
  contrôle du fichier et le `rename`; le contenu peut aussi changer en gardant
  taille et horodatage identiques.
- La sauvegarde ne synchronise pas le répertoire parent et ne conserve pas les
  ACL, attributs étendus ou liens physiques du fichier remplacé.
- Seuls `SIGTERM` et le rendu sur signal ont été exercés; les autres chemins de
  signal et le redimensionnement restent à valider sur plusieurs terminaux.
- Les nouveaux fichiers n’ont pas encore de dialogue de sauvegarde sous un
  autre nom.
- Seule la cible macOS arm64 a été construite et exercée. Windows natif exige un
  backend console Win32; Linux et macOS Intel doivent être testés avant toute
  annonce de compatibilité.
- Le logo PNG est présent dans `assets/logo.png`, mais un TUI ne peut pas le
  présenter de façon portable; il n’est pas intégré au binaire.
- Pas de tests automatisés d’installateur ni de distribution indépendante du
  compilateur.

## Fichiers ajoutés ou modifiés pour VFD

- Ajoutés : `vfd-editor/README.md`, sources Vitte et C sous `vfd-editor/src/`,
  `vfd-editor/build.sh`, tests sous `vfd-editor/tests/`, et ce rapport.
- Modifiés : `scripts/vitte` pour l’option `build --main-symbol`, avec un test
  de non-régression dans `tests/cli/run`; `.gitignore` pour exclure les
  binaires générés sous `vfd-editor/build/`.
- Non modifiés par cette tâche : grammaire Vitte, architecture du compilateur,
  extension Visual Studio Code, intégrations éditeurs et site officiel.
