# VFD Editor — état actuel

VFD-E est un éditeur terminal dont le modèle de document et l'interface sont
écrits en Vitte, avec un pont POSIX en C pour le terminal et les fichiers.

## Compatibilité du compilateur

Le backend LLVM actuel ne couvre pas encore tous les pointeurs et agrégats
utilisés par les sources VFD-E. Les résultats d'anciens builds ne valident pas
le backend LLVM actuel. Le projet ne doit pas être présenté comme un exemple
LLVM fonctionnel tant que son build complet et ses tests n'ont pas passé avec
la version LLVM officiellement prise en charge.

Une fois ces fonctionnalités abaissées, le build devra utiliser LLVM 23.1.8
ou plus récent, Make et un compilateur C hôte. Le pont terminal reste POSIX et
ne constitue pas une implémentation Windows.

## Fonctionnement documenté

Les limites de l'éditeur restent celles de son propre code : buffer de taille
fixe, absence de Save As, dépendance aux appels POSIX, et tests PTY
conditionnels à `expect`. Ces fonctions et leurs limites ne prouvent pas la
compatibilité du compilateur LLVM avec l'ensemble du programme.

Avant de publier une nouvelle preuve, exécuter `./vfd-editor/build.sh` et
`./vfd-editor/tests/run.sh` avec le backend LLVM actuel et joindre les versions
du compilateur, de LLVM, du système et du compilateur C.
