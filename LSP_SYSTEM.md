# Vitte Language Server

## État et architecture

Le serveur sémantique natif est distribué sous le nom `vitte-lsp`. Lancez-le
directement avec `vittec serve --stdio` ou `vitte-lsp --stdio`. `vittec serve`
remplace son processus par le serveur situé à côté du compilateur ou trouvé sur
`PATH`; stdout reste réservé au protocole et les journaux vont sur stderr.

- `lsp/main.c` fournit l’entrée du serveur.
- `lsp/transport.c` lit et écrit JSON-RPC 2.0 avec des trames `Content-Length`.
- `lsp/json.c` fournit l’analyse JSON avec des limites de taille et de récursion.
- `lsp/server.c` détient la session, les workspaces, les documents ouverts,
  leurs versions, les analyses sémantiques et les handlers LSP.
- `include/vfs.h` et `src/vfs.c` fournissent les URI, chemins canoniques,
  workspaces multiples, overlays éditeur, tombstones, lectures et snapshots
  partagés par le serveur et le compilateur.
- `src/editor.c` sérialise l’instantané sémantique versionné consommé par le
  serveur.

À l’ouverture, à chaque changement complet de texte, à la sauvegarde et au
changement de workspace, le serveur transmet le tampon non enregistré au
compilateur avec `--editor-json --diagnostic-format json`. Le compilateur
réutilise son lexer, son parseur, son analyse sémantique, la résolution des
imports et ses diagnostics. Il n’émet pas de LLVM IR ni de binaire. Le serveur
conserve l’instantané complet de chaque version analysée. Hover, navigation,
références, renommage, informations de types, symboles et tokens répondent
depuis cet instantané, sans lancer un nouveau compilateur pour chaque requête.
Le serveur passe aussi un snapshot VFS versionné au processus d’analyse. Le
chargeur de modules consulte d’abord les documents ouverts du snapshot, puis le
disque; les modifications non sauvegardées des modules importés sont visibles
par le contrôle sémantique.

Une nouvelle version déclenche encore une passe sémantique complète pour le
document après une modification de code. Cas réutilisable sûr : pour un
document valide sans import, l’ajout ou le retrait de blancs ou de commentaires
à la fin conserve le snapshot sémantique et ses diagnostics, car les positions source
déjà publiées ne bougent pas. Le serveur avance alors la révision sans relancer
vittec. Il ne réutilise pas les objets du parseur, du typage ou du HIR pour les
autres modifications; celles-ci reprennent l’analyse complète. Les compteurs
`semanticReuse.total` et `semanticReuse.trailingTrivia` dans
`vitte/statistics` rendent ce raccourci observable. L’analyse est synchrone et
limitée à cinq secondes. Le serveur ne partage pas d’objets LLVM entre threads
et n’initialise pas LLVM. Le serveur traite un message à la fois. Il n’indexe
pas les fichiers fermés du workspace.

## Protocole et capacités

Le serveur gère `initialize`, `initialized`, `shutdown`, `exit`, la
synchronisation complète (`change: 1`), `didOpen`, `didChange`, `didSave`,
`didClose`, les changements de workspace et les notifications de création,
renommage, suppression et changement externe de fichiers. Les positions
UTF-8, UTF-16 ou UTF-32 sont
négociées à l’initialisation; UTF-16 est utilisé par défaut. Les versions
antérieures d’un document sont ignorées et la fermeture efface ses diagnostics
et son instantané.

Il annonce et traite les requêtes suivantes pour les documents ouverts :

- `textDocument/formatting`, `textDocument/rangeFormatting` et
  `textDocument/onTypeFormatting` (à l’insertion d’un saut de ligne; une édition
  de plage n’est émise que si aucun changement hors de cette plage n’est requis);
- `textDocument/hover`;
- `textDocument/completion`, `completionItem/resolve` et
  `textDocument/signatureHelp`;
- `textDocument/definition`, `textDocument/declaration`,
  `textDocument/typeDefinition` et `textDocument/references`;
- `textDocument/documentHighlight`, `textDocument/documentLink`,
  `textDocument/foldingRange` et `textDocument/selectionRange`;
- `textDocument/inlayHint` pour les types inférés des déclarations locales;
- `textDocument/prepareRename` et `textDocument/rename`;
- `textDocument/documentSymbol`;
- `textDocument/semanticTokens/full`.

Le protocole expérimental `initialize.params.experimental.vitte.protocolVersion`
accepte la version `1` et rejette les versions non prises en charge. Les
requêtes personnalisées `vitte/session`, `vitte/typeInformation` et
`vitte/statistics` exposent la version du protocole, le type du snapshot
sémantique v1 et le schéma `vitte.server-statistics` version 1. Le VFS
traite plusieurs dossiers racine et les notifications de création,
renommage, suppression et modification externe des fichiers. Les changements
de workspace réanalysent les documents ouverts pour tenir compte de la
résolution de modules.

La complétion couvre les symboles du snapshot et les membres d’un accès direct
tel que `value.field`; elle ne déduit pas le type de toute expression arbitraire.
Les requêtes de symbole du workspace ne sont pas annoncées : le serveur ne
maintient pas encore un index exhaustif des fichiers fermés. Les identités de
symboles et les positions de l’API snapshot sont locales à la réponse; le
serveur convertit les positions vers l’encodage LSP négocié. Les références
couvrent le document analysé et les unités de module chargées pendant son
contrôle.

`$/cancelRequest` est accepté comme notification JSON-RPC. Les recherches
sémantiques répondent depuis la mémoire et finissent dans le traitement courant;
une annulation reçue après leur réponse n’a plus d’effet. L’analyse synchrone
déclenchée par `didChange` n’est pas interrompue par une notification client.
Les diagnostics d’un document syntaxiquement ou sémantiquement invalide sont
publiés, mais cet état ne produit pas d’instantané sémantique valide; les
requêtes sémantiques retournent alors un résultat vide jusqu’à une version
valide.

Les messages inconnus avec identifiant reçoivent l’erreur `Method not found`;
les notifications inconnues ne reçoivent pas de réponse. Le formatage n’écrit
pas directement le fichier. Les requêtes d’implémentation, CodeAction, CodeLens,
call hierarchy et type hierarchy ne sont pas annoncées, car le snapshot actuel
ne fournit pas les relations sémantiques nécessaires.

## Protocole de snapshot

`vittec --editor-json` retourne `vitte.semantic-analysis`, schéma version 1,
avec les scopes, symboles, imports et occurrences. Une occurrence décrit son
nom, son type, sa déclaration et sa position d’utilisation. Les IDs de symbole
sont locaux au snapshot; les champs utilisent leur position de définition.
`length` compte les octets UTF-8, tandis que les positions suivent les colonnes
du lexer Vitte. La page [API sémantique éditeur](docs/tools/compiler-editor-api.md)
documente les champs.

## Workspace, limites et portabilité

Les racines viennent de `workspaceFolders`, puis de `rootUri`, puis du dossier
courant. Le compilateur reçoit le chemin source du document, les racines du
workspace et les chemins de modules/packages applicables. Les documents ouverts
sont limités à 256; les diagnostics à 8 MiB; les instantanés à 64 MiB et une
analyse à cinq secondes. Le framing limite un message à 16 MiB. Le serveur
utilise les API POSIX `fork`, `exec`, `poll` et pipes; Windows natif n’est pas
pris en charge. Utilisez des binaires `vittec` et `vitte-lsp` issus du même
toolchain et définissez `VITTEC` si la découverte automatique ne trouve pas le
compilateur.

## Intégrations et validation

Le serveur est indépendant des grammaires TextMate et des snippets éditeur.
Les clients LSP peuvent le lancer en stdio. Le test de protocole est
`tests/lsp/run.py`; cette suite doit être maintenue avec les capacités
annoncées. Les vérifications de compilation effectuées pour cette mise à jour
sont `make .bin/vittec .bin/vitte-lsp`; la suite LSP n’a pas été exécutée dans
cette mise à jour.
