# Shoebill IDE — Refonte et développement maximal

## 1. Objectif général

Transformer Shoebill IDE en environnement de développement intégré complet, professionnel, performant, autonome et multiplateforme, spécialement conçu pour le langage Vitte.

Répertoire du projet :

`/Users/vincent/Documents/Github/vitte/shoebill-editor`

Conserver les fondations existantes :

- Vitte pour la logique applicative.
- C17 pour les interfaces natives.
- SDL3 et SDL3_ttf pour l'interface graphique.
- LLVM pour la compilation Vitte.
- Architecture modulaire.
- Gap buffer existant, sauf justification technique d'un remplacement.

Ne pas utiliser Electron, Chromium, Qt, GTK ou une interface web. Ne pas transformer Shoebill en extension Visual Studio Code.

## 2. Règles impératives

- Analyser intégralement le code existant avant toute modification.
- Respecter la grammaire actuelle du langage Vitte.
- Ne pas inventer de syntaxe Vitte non prise en charge.
- Réutiliser les fonctionnalités existantes du compilateur.
- Préserver les fonctionnalités déjà opérationnelles.
- Ne pas créer de stubs, de fonctions fictives ou de boutons sans action.
- Ne pas simuler les résultats de compilation.
- Implémenter les fonctionnalités de bout en bout.
- Compiler et tester régulièrement.
- Corriger les erreurs et avertissements pertinents.
- Privilégier Vitte lorsque ses capacités le permettent.
- Limiter le C aux fonctionnalités natives nécessaires.
- Ne pas introduire de dépendances lourdes sans justification.
- Ne pas modifier le compilateur Vitte sans nécessité technique démontrée.
- Ne pas annoncer une fonctionnalité comme terminée sans validation réelle.

## 3. Éditeur de texte

Développer un moteur d'édition complet :

- Ouverture simultanée de plusieurs fichiers.
- Onglets déplaçables et fermables.
- Documents non sauvegardés.
- Annulation et rétablissement.
- Sélection simple et multiple.
- Curseurs multiples.
- Sélection rectangulaire.
- Copier, couper, coller.
- Presse-papiers natif.
- Duplication de lignes.
- Déplacement de lignes.
- Suppression de lignes.
- Commentaires et décommentaires.
- Indentation et désindentation.
- Indentation automatique.
- Fermeture automatique des parenthèses et guillemets.
- Recherche et remplacement.
- Recherche par expressions régulières.
- Recherche sensible à la casse.
- Recherche dans l'ensemble du projet.
- Navigation vers une ligne et une colonne.
- Numérotation des lignes.
- Défilement horizontal et vertical.
- Retour automatique à la ligne configurable.
- Affichage des caractères invisibles.
- Guides d'indentation.
- Surlignage de la ligne active.
- Correspondance des parenthèses.
- Pliage du code.
- Minimap configurable.
- Édition de fichiers volumineux.
- Gestion UTF-8.
- Gestion LF et CRLF.
- Sauvegarde automatique configurable.
- Sauvegarde atomique.
- Récupération des documents après un arrêt inattendu.
- Détection des modifications externes.

## 4. Support avancé du langage Vitte

Intégrer complètement la grammaire officielle du compilateur.

- Coloration syntaxique réelle.
- Coloration sémantique.
- Reconnaissance des mots-clés.
- Reconnaissance des types primitifs.
- Reconnaissance des procédures.
- Reconnaissance des structures.
- Reconnaissance des génériques.
- Reconnaissance des constantes et variables.
- Reconnaissance des imports.
- Reconnaissance des commentaires.
- Reconnaissance des chaînes et séquences d'échappement.
- Reconnaissance des littéraux numériques.
- Détection des erreurs lexicales.
- Détection des erreurs syntaxiques.
- Détection des erreurs sémantiques.
- Autocomplétion contextuelle.
- Suggestions de symboles.
- Suggestions des modules de la bibliothèque standard.
- Informations sur les types.
- Informations sur les signatures.
- Documentation au survol.
- Navigation vers les définitions.
- Navigation vers les déclarations.
- Recherche des références.
- Renommage des symboles.
- Analyse des imports.
- Détection des imports inutilisés.
- Détection des variables inutilisées.
- Actions correctives.
- Formatage automatique.
- Formatage à la sauvegarde.
- Formatage d'une sélection.
- Intégration du serveur LSP Vitte s'il existe et fonctionne.
- Intégration Tree-sitter si la grammaire existante est compatible.

Ne pas dupliquer inutilement les analyseurs du compilateur.

## 5. Compilateur intégré

Activer intégralement le bridge compilateur.

- Détection automatique du compilateur Vitte.
- Configuration manuelle du chemin du compilateur.
- Détection de llvm-config.
- Affichage des versions.
- Vérification syntaxique.
- Compilation du fichier courant.
- Compilation du projet complet.
- Exécution du programme.
- Arrêt du programme.
- Recompilation.
- Nettoyage des artefacts.
- Configuration des arguments.
- Configuration des variables d'environnement.
- Configuration du répertoire de travail.
- Profils Debug et Release selon les options réellement disponibles.
- Compilation asynchrone.
- Annulation d'une compilation.
- Capture stdout et stderr.
- Affichage des codes de sortie.
- Affichage du temps de compilation.
- Historique des compilations.
- Navigation depuis une erreur vers le fichier et la ligne concernés.
- Affichage du code assembleur généré.
- Affichage de l'IR LLVM lorsque le compilateur le permet.
- Configuration des architectures cibles réellement prises en charge.

Utiliser les commandes réelles du compilateur et ne pas inventer d'options CLI.

## 6. Terminal intégré

Implémenter un véritable terminal interactif.

- PTY natif sur les systèmes Unix compatibles.
- ConPTY sous Windows.
- Plusieurs sessions simultanées.
- Onglets de terminal.
- Redimensionnement dynamique.
- Gestion des séquences ANSI.
- Couleurs ANSI 16 et 256 couleurs.
- True Color RGB.
- Historique de défilement.
- Sélection de texte.
- Copier-coller.
- Recherche dans le terminal.
- Gestion des signaux.
- Interruption Ctrl-C.
- Gestion de la taille du terminal.
- Support Bash, Zsh, Fish et PowerShell selon la plateforme.
- Configuration du shell par défaut.
- Fermeture propre des processus.
- Support des applications interactives compatibles VT100/xterm.
- Gestion des entrées et sorties sans bloquer l'interface graphique.

Ne pas confondre un simple panneau de logs avec un émulateur de terminal.

## 7. Débogueur

Développer un véritable débogueur natif.

- Intégration LLDB sur macOS.
- Intégration GDB sur Linux et les plateformes compatibles.
- Utilisation de DAP lorsque pertinent.
- Points d'arrêt.
- Points d'arrêt conditionnels.
- Exécution pas à pas.
- Step Into.
- Step Over.
- Step Out.
- Continue.
- Pause.
- Stop.
- Redémarrage.
- Pile d'appels.
- Variables locales.
- Variables globales.
- Arguments des procédures.
- Expressions surveillées.
- Inspection mémoire.
- Inspection des registres.
- Désassemblage.
- Affichage du code source associé.
- Navigation entre les threads.
- Détection des exceptions et signaux.
- Affichage des informations DWARF disponibles.

Ne pas considérer ptrace comme une solution universelle. Adapter le backend aux contraintes de chaque système.

Si le compilateur ne produit pas encore les informations de débogage nécessaires, identifier précisément les limitations et ne pas simuler les fonctionnalités indisponibles.

## 8. Explorateur de fichiers

- Ouverture de dossiers.
- Gestion des espaces de travail.
- Arborescence interactive.
- Création de fichiers.
- Création de dossiers.
- Renommage.
- Déplacement.
- Copie.
- Suppression avec confirmation.
- Actualisation automatique.
- Recherche de fichiers.
- Filtrage par extension.
- Affichage configurable des fichiers cachés.
- Prise en charge de `.gitignore`.
- Détection des liens symboliques.
- Menus contextuels.
- Glisser-déposer.
- Ouverture dans le gestionnaire de fichiers natif.
- Copie des chemins absolus et relatifs.

## 9. Gestion des projets Vitte

- Création de projets.
- Modèles de projets.
- Applications console.
- Bibliothèques.
- Applications graphiques.
- Gestion des fichiers `.vit` et `.vitl`.
- Détection des points d'entrée.
- Détection des packages.
- Navigation dans la bibliothèque standard.
- Visualisation des dépendances.
- Configuration de compilation.
- Configuration d'exécution.
- Historique des projets récents.
- Restauration des espaces de travail.
- Gestion de plusieurs dossiers racines.

Respecter les formats de configuration réellement utilisés par Vitte.

## 10. Intégration Git

Utiliser Git installé sur le système.

- Détection des dépôts.
- Initialisation.
- Clonage.
- Affichage du statut.
- Fichiers modifiés.
- Fichiers non suivis.
- Staging et unstaging.
- Commits.
- Historique.
- Branches.
- Tags.
- Fetch.
- Pull.
- Push.
- Diff intégré.
- Comparaison côte à côte.
- Affichage des modifications dans la marge de l'éditeur.
- Blame.
- Stash.
- Gestion des conflits.
- Affichage des sous-modules.

Ne jamais effectuer automatiquement d'opérations destructrices sur les dépôts.

## 11. Interface graphique professionnelle

Créer une interface cohérente, moderne et entièrement native.

- Barre de menus.
- Barre d'outils.
- Barre latérale.
- Explorateur de fichiers.
- Éditeur central.
- Onglets.
- Panneau de compilation.
- Panneau de problèmes.
- Panneau de terminal.
- Panneau de débogage.
- Panneau de symboles.
- Panneau Git.
- Barre de statut.
- Palette de commandes.
- Menus contextuels.
- Fenêtres de dialogue.
- Notifications.
- Panneaux redimensionnables.
- Panneaux masquables.
- Éditeurs divisés horizontalement et verticalement.
- Thème sombre.
- Thème clair.
- Thèmes personnalisables.
- Polices configurables.
- Zoom.
- Support HiDPI et Retina.
- Navigation complète au clavier.
- Gestion correcte du focus.
- Support des claviers AZERTY et QWERTY.
- Support des méthodes de saisie IME.
- Support de l'accessibilité lorsque les API natives le permettent.

Ne pas simplement reproduire Visual Studio Code. Développer une identité graphique propre à Shoebill.

## 12. Paramètres

Créer un système de configuration persistant.

- Paramètres globaux.
- Paramètres par projet.
- Paramètres par langage.
- Raccourcis personnalisables.
- Taille de police.
- Famille de police.
- Taille d'indentation.
- Thème.
- Sauvegarde automatique.
- Configuration du compilateur.
- Configuration du terminal.
- Configuration du débogueur.
- Configuration Git.
- Réinitialisation des paramètres.
- Validation des configurations.
- Migration entre versions.

## 13. Extensions

Concevoir progressivement une API d'extension stable.

- Manifestes d'extensions.
- Activation et désactivation.
- Enregistrement de commandes.
- Ajout de thèmes.
- Ajout de langages.
- Ajout de snippets.
- Ajout de panneaux.
- Événements de l'éditeur.
- Intégration de serveurs LSP.
- Gestion des versions.
- Vérification de compatibilité.
- Permissions explicites.
- Isolation des extensions lorsque possible.

Ne pas prétendre qu'une extension est isolée si elle possède un accès natif complet au processus.

## 14. Tests et performances

- Tests unitaires.
- Tests d'intégration.
- Tests du moteur d'édition.
- Tests du gap buffer.
- Tests du lexer.
- Tests du parser de symboles.
- Tests des opérations fichiers.
- Tests du terminal.
- Tests de compilation.
- Tests de sauvegarde.
- Tests de récupération après incident.
- Tests Unicode.
- Tests de non-régression.
- Tests des raccourcis clavier.
- Tests de fichiers volumineux.
- Benchmarks reproductibles.
- AddressSanitizer.
- UndefinedBehaviorSanitizer.
- Détection des fuites mémoire.
- Vérification des dépassements de capacité.
- Vérification des allocations.
- Gestion correcte des ressources natives.
- Réduction des allocations inutiles.
- Rendu incrémental.
- Mise en cache des glyphes.
- Tokenisation incrémentale.
- Analyse syntaxique en arrière-plan.
- Compilation asynchrone.
- Interface graphique réactive.

Mesurer les performances avant et après les optimisations.

## 15. Compatibilité multiplateforme

Préparer les backends pour :

- macOS ARM64.
- macOS x86_64.
- Linux x86_64.
- Linux AArch64.
- Linux i386.
- Windows x86_64.
- Windows ARM64.
- FreeBSD x86_64.
- FreeBSD AArch64.

Distinguer la compatibilité de l'éditeur, du runtime, de SDL3 et du compilateur Vitte.

Ne déclarer une plateforme comme prise en charge qu'après compilation et tests sur cette plateforme.

## 16. Distribution

- Application `.app` macOS.
- Package `.pkg` macOS.
- Binaire universel macOS lorsque les deux architectures sont disponibles.
- Packages Debian.
- Packages RPM.
- Archives Linux.
- Installateur Windows.
- Packages FreeBSD.
- Icône officielle.
- Informations de version.
- Métadonnées système.
- Associations des extensions `.vit` et `.vitl`.
- Installation et désinstallation propres.
- Signature et notarisation lorsque les certificats nécessaires sont disponibles.
- Sommes de contrôle des distributions.
- Build reproductible autant que possible.

## 17. Architecture interne

Organiser le projet en modules cohérents :

- application
- core
- editor
- buffer
- document
- workspace
- project
- filesystem
- syntax
- parser
- semantic
- completion
- diagnostics
- formatter
- symbols
- navigation
- refactor
- compiler
- build
- runner
- terminal
- debugger
- git
- lsp
- extensions
- commands
- shortcuts
- settings
- themes
- graphics
- renderer
- widgets
- layout
- panels
- dialogs
- events
- platform
- accessibility
- logging
- recovery
- tests
- benchmarks

Créer les modules en fonction des besoins réels. Éviter les fichiers vides et les abstractions sans utilité.

## 18. Ordre de réalisation

Phase 1 : stabilisation de l'existant et audit technique.

Phase 2 : éditeur multifichier, presse-papiers, annulation et recherche.

Phase 3 : coloration syntaxique et analyse du langage.

Phase 4 : explorateur, espaces de travail et gestion des projets.

Phase 5 : compilation intégrée et diagnostics interactifs.

Phase 6 : terminal complet.

Phase 7 : navigation, symboles, autocomplétion et LSP.

Phase 8 : intégration Git.

Phase 9 : débogueur.

Phase 10 : paramètres, thèmes et extensions.

Phase 11 : optimisation, sécurité, tests et distribution.

## 19. Validation finale

Pour chaque phase :

1. Inspecter le code existant.
2. Implémenter les fonctionnalités.
3. Compiler.
4. Exécuter les tests.
5. Corriger les problèmes.
6. Vérifier les régressions.
7. Documenter les limitations réelles.
8. Passer à la phase suivante.

À la fin, fournir :

- La liste des fichiers créés et modifiés.
- Les fonctionnalités effectivement opérationnelles.
- Les résultats réels des compilations.
- Les résultats réels des tests.
- Les benchmarks mesurés.
- Les limitations restantes.
- Les plateformes effectivement validées.
- Les commandes de compilation et d'installation.

Commencer immédiatement par l'audit et l'implémentation. Ne pas se limiter à rédiger un plan ou un rapport. Produire du code fonctionnel, testé et intégré à Shoebill IDE.