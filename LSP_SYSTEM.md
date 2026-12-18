# Vitte Language Server

## État

Ce dépôt contient un serveur LSP natif en C, livré sous le nom `vitte-lsp`.
Le serveur réutilise le compilateur réel pour publier des diagnostics. Il
constitue une première tranche utilisable du protocole, pas encore l’ensemble
des fonctions d’IDE demandées dans le cahier des charges.

Version vérifiée dans ce checkout : `1.0_12.2026`. Le transport et les messages
suivis s’appuient sur JSON-RPC 2.0 et le protocole LSP 3.17. Les capacités
annoncées restent limitées aux fonctions effectivement disponibles.

## Architecture réelle

- `lsp/main.c` fournit `vitte-lsp [--stdio|--help|--version]`.
- `lsp/server.c` gère l’état du serveur, les documents ouverts, leur version,
  les positions, les diagnostics, la découverte de `vittec` et le processus
  d’analyse.
- `lsp/transport.c` lit et écrit les trames `Content-Length` sur stdin/stdout.
- `lsp/json.c` analyse le JSON avec des limites de taille et de récursion,
  sans bibliothèque externe.
- `lsp/server.c` délègue `textDocument/formatting` au même moteur C que
  `vitte-fmt`, sur le tampon non enregistré du document ouvert.
- `scripts/vitte lsp` délègue au même exécutable. Il n’existe pas deux
  implémentations du serveur.
- Les installations source POSIX placent `vitte-lsp` dans `bin/`, les pages
  LSP dans `share/doc/vitte/lsp/` et les ressources d’éditeurs dans
  `share/vitte/editors/`. Aucun réglage personnel d’éditeur n’est modifié.
  L’installateur Windows annonce l’absence du serveur natif.

Pour chaque document analysé, le serveur transmet le texte en mémoire à
`vittec --check --diagnostic-format json -` au moyen d’un pipe. Il réutilise
ainsi le lexer, le parseur, l’analyse sémantique, la résolution des imports et
les codes de diagnostic du compilateur. Il ne lance ni QBE ni l’éditeur de
liens, n’écrit pas le tampon source dans le projet et ne contacte aucun service
réseau. Les messages ordinaires et erreurs de processus vont sur stderr ;
stdout reste réservé au protocole.

## Méthodes et capacités

Le serveur gère :

- `initialize`, `initialized`, `shutdown` et `exit` ;
- `textDocument/didOpen`, `didChange`, `didSave` et `didClose` ;
- la publication serveur vers client `textDocument/publishDiagnostics` ;
- la négociation des positions UTF-8, UTF-16 ou UTF-32, UTF-16 étant la valeur
  par défaut ;
- les requêtes inconnues avec l’erreur JSON-RPC `Method not found` et les
  notifications inconnues sans réponse, comme le prévoit le protocole.

La synchronisation annoncée est complète (`change: 1`). Les versions
antérieures d’un document sont ignorées ; une correction ou la fermeture du
document efface les anciens diagnostics. `$/cancelRequest` est reconnu comme
notification, mais ne peut pas interrompre une analyse déjà en cours. Une
requête portant ce nom est rejetée comme invalide. Les notifications `initialize`
et `shutdown` sans identifiant sont ignorées sans réponse JSON-RPC ; `shutdown`
ne change d'état que lorsqu'il est reçu comme requête. La réutilisation d'un
emplacement de document ne modifie pas le compte si l'allocation de son URI
échoue.

Le serveur annonce aussi `documentFormattingProvider` et implémente
`textDocument/formatting` uniquement pour un document ouvert. Il retourne un
TextEdit qui remplace le document complet, calculé depuis le tampon en mémoire
et encodé dans la convention de positions négociée UTF-8/16/32. Le serveur ne
réécrit jamais le fichier. Les documents invalides reçoivent une liste vide
d’éditions et un message de diagnostic va sur stderr. Le formatage de plage et
le formatage à la frappe ne sont pas annoncés.

Les diagnostics conservent le code et le message du compilateur, portent la
source `vittec` et incluent la version du document. Si le compilateur manque ou
si son exécution échoue ou dépasse le délai, le serveur publie un diagnostic
`LSP` explicatif. Les diagnostics d’avertissement ou d’information ne sont pas
inventés lorsque le compilateur n’en fournit pas.

### Capacités reportées

Le serveur n’annonce et n’implémente pas encore : complétion, résolution de
complétion, hover, aide à la signature, définition, déclaration, références,
renommage, symboles de document ou d’espace de travail, tokens sémantiques,
actions de code, formatage de plage/à la frappe, pliage, hints, liens de document, diagnostics pull,
index du workspace ou cache sémantique. Les demandes LSP correspondantes
reçoivent une erreur de méthode inconnue.

Le serveur ne peut pas encore analyser utilement la plupart des documents
syntaxiquement incomplets : l’analyse repose sur le résultat du compilateur
complet. La synchronisation incrémentale, les analyses asynchrones et
l’annulation effective sont également à implémenter.

## Projets, imports et limites de ressources

Le dossier de travail vient de `rootUri`, puis du premier `workspaceFolder`,
puis du dossier courant. Le chemin de modules passé au compilateur inclut le
dossier du document, `.vitte/packages`, `package/`, le package installé détecté
près de `vittec` et les valeurs existantes de `VITTE_PATH` ou
`VITTE_PACKAGE_PATH`. Un import réel depuis `.vitte/packages` est couvert par
le test du protocole.

Il n’y a pas d’indexation de projet : seul le document ouvert est soumis à
l’analyse, même si les imports lus par le compilateur fournissent leur contenu
au contrôle sémantique. Le serveur traite un message et une analyse à la fois.
Les limites actuelles sont : 8 KiB pour les en-têtes, 16 MiB par trame, 128
niveaux d’imbrication JSON, un million de jetons JSON, 256 documents ouverts,
8 MiB de sortie de diagnostics et cinq secondes par analyse.

## Éditeurs

| Éditeur | État observé |
| --- | --- |
| Emacs avec Eglot/Flymake | Session réelle réussie sur le poste de test : Flymake reçoit le diagnostic `E0501` du serveur. |
| VS Code / VSCodium | Le serveur TypeScript intégré reste le défaut et son intégration au formateur n’est pas validée. Le serveur C natif fournit `textDocument/formatting` lorsque le client sélectionne explicitement `vitte-lsp`; le test de protocole natif passe. |
| Neovim, Vim, Helix, Zed | Exemples de configuration fournis ; aucune session client n’a été exécutée dans cette validation. |
| Autres clients LSP | Le transport standard peut être configuré manuellement ; aucune compatibilité spécifique n’est certifiée. |

Les fichiers de configuration et leur niveau de preuve figurent dans
[`docs/lsp/editors/`](docs/lsp/editors/). Les grammaires TextMate et les
snippets existants restent des fonctions d’édition séparées du serveur LSP.

## Plateformes

| Plateforme | État pour `vitte-lsp` |
| --- | --- |
| macOS Apple Silicon, arm64 | Compilation native, tests de protocole et session Emacs/Eglot exécutés sur l’hôte disponible. |
| macOS Intel, x86_64 | Non testé. |
| Linux x86_64 et arm64 | Non testé spécifiquement pour le serveur dans cette validation. Le code est POSIX, mais cela ne constitue pas une preuve d’exécution Linux. |
| FreeBSD | Non testé. |
| Windows natif, x86_64/ARM64 | Non pris en charge : le serveur utilise `fork`, `exec`, `poll` et les pipes POSIX. WSL utilise le binaire Linux dans WSL et n’est pas une intégration Windows native. |

L’état « compilé/testé » ici ne certifie pas toutes les versions du système,
les installateurs de chaque plateforme ou la compatibilité avec tout binaire
de compilateur. Il faut fournir `VITTEC` si le compilateur correspondant
n’est pas trouvé à côté du serveur ou sur `PATH`.

## Tests exécutés

Le test automatisé `tests/lsp/run.py` couvre :

- trames fragmentées, `Content-Length` invalide, JSON invalide et requête
  JSON-RPC invalide ;
- notifications `initialize`/`shutdown` sans ID ignorées sans réponse, puis
  validation qu'une vraie requête d'initialisation/arrêt fonctionne toujours ;
- initialisation, négociation des capacités, arrêt et sortie ;
- rejet explicite des méthodes non implémentées, dont `textDocument/hover` et
  `workspace/executeCommand`, et silence pour une notification inconnue ;
- diagnostic sémantique réel `E0501`, effacement après correction ou fermeture,
  et ignorance d’une ancienne version de document ;
- positions Unicode UTF-8, UTF-16 et UTF-32, fichiers `.vit`/`.vitl` et import
  d’un package de workspace ;
- connexion réelle d’Emacs/Eglot, quand Emacs est présent, et transmission du
  diagnostic par Flymake.

La même suite a aussi été exécutée sur une construction Clang avec
AddressSanitizer et UndefinedBehaviorSanitizer ; elle passe sur l’hôte macOS
arm64.

Les commandes de validation utilisées sont :

```sh
make .bin/vitte-lsp .bin/vittec
python3 tests/lsp/run.py .bin/vitte-lsp .bin/vittec
./.bin/vitte lsp --version
```

Le test Eglot a reçu `vittec [E0501]: Unknown object 'not_known'`. Dans le
dernier `make check` exécuté pour cette mise à jour, la suite `lsp` passe ; le
total du dépôt est de 16 suites passées et 4 en échec (`semantic`, `compiler-language`, `qbe-native`, `stdlib`)
à cause de diagnostics existants dans `package/core/numeric.vitl`,
`package/core/arithmetic.vitl` et `tests/vitte/array_algorithms.vit`. Ces échecs
ne sont pas des échecs de la suite LSP.

`bash installer/tests/run.sh` passe ses 16 contrôles statiques, de dépendances
et de simulation. Le parcours `--integration` n’a pas été lancé : il dépend du
`make check` complet, qui échoue sur les suites citées ci-dessus. La compilation
TypeScript de l’extension VS Code réussit ; ses trois tests ciblés de
compatibilité serveur passent. Son ensemble `npm run test:unit` compte 44 tests
réussis et 6 échecs de grammaire, snippets, matrice ou données de l’extension,
hors du nouveau test ciblé LSP. Le contrôle `npm run check:manifest` signale
également trois écarts préexistants entre l’identifiant de langue, les
extensions et les contributions de grammaire/snippets. `npm ci` signale aussi
22 avis de vulnérabilité dans l’arbre de dépendances de l’extension (1 faible,
16 modérés, 4 élevés, 1 critique) ; leur remédiation reste à traiter dans le
projet d’extension.

Un staging temporaire par `make install` puis `make uninstall` confirme la
présence et le retrait du binaire, de la documentation LSP et des exemples
éditeur, y compris avec un `DESTDIR` et un `PREFIX` contenant des espaces.
L’installation système complète n’a pas été lancée. Le build Jekyll de la
documentation vitte-lang.org a été effectué sans déploiement ; son validateur
a confirmé les liens internes de 84 pages.

Aucun benchmark de latence ou de mémoire n’a été réalisé ; le seuil de cinq
secondes est une limite d’exécution, pas une mesure de performance.

## Fichiers LSP et intégrations

Le serveur et son test vivent dans `lsp/` et `tests/lsp/run.py`. La
documentation utilisateur est dans `docs/lsp/`. Les exemples éditeurs sont
dans `editors/neovim/` et `editors/helix/`. L’intégration VS Code possède un
test unitaire de compatibilité de version pour accepter le format de version
du serveur natif explicitement sélectionné ; elle ne remplace pas le serveur
TypeScript embarqué.

Les pages d’installation et de dépannage doivent continuer à décrire les
plateformes réellement testées. Aucune archive de téléchargement publique ni
signature/checksum de release dédiée à `vitte-lsp` n’est publiée par ce travail.
La documentation de développement en ligne n’a pas été déployée.

## Travaux restants

1. Rendre l’analyse asynchrone et annulable, avec une gestion robuste de
   plusieurs documents et une stratégie de versions obsolètes pendant le
   calcul.
2. Exposer un instantané sémantique stable du compilateur, puis implémenter et
   tester complétion, hover, signature, navigation, références et renommage à
   partir des identités de symboles réelles.
3. Ajouter symboles, actions de code, tokens sémantiques et support des
   diagnostics pull uniquement lorsque les contrats du compilateur
   existent.
4. Ajouter indexation/cache de workspace et mesures reproductibles de
   latence/mémoire sur de grands projets.
5. Tester VS Code et au moins un client Neovim/Helix, puis construire et
   tester Linux x86_64/arm64, macOS Intel et FreeBSD. Ajouter un workflow CI
   natif par plateforme lorsque des runners sont disponibles.
6. Définir les artefacts versionnés, sommes SHA-256 et documentation de release
   avant d’annoncer des téléchargements publics.

Le serveur offre diagnostics, synchronisation des documents ouverts et
formatage de document complet. Chaque autre capacité doit être implémentée et
validée indépendamment avant d’être annoncée.
