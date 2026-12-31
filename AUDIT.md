# Audit de migration LLVM

## État

Le backend LLVM est maintenant le seul chemin de génération native du build
principal. Les anciens fichiers du générateur et leurs supports ont été retirés du
build maintenu. La référence du comportement scalaire a été reconstruite dans
un répertoire isolé depuis le commit `4246724287807397443ca4ce894091938f0e66df`;
le même harnais C passe sur l’objet de référence et l’objet LLVM actuel. Voir
[`tests/llvm/reference-baseline.md`](tests/llvm/reference-baseline.md).

Le frontend C, sa grammaire et ses règles sémantiques restent indépendants de
LLVM. Le backend courant utilise LLVM-C API, vérifie les modules, configure le
TargetMachine, lance PassBuilder, et émet LLVM IR, bitcode, assembleur ou objet
natif.

## Validation réalisée le 29 décembre 2026

- Build Make du compilateur, du LSP, du formateur et du débogueur sous macOS
  ARM64 avec LLVM 23.1.8.
- Build CMake Release du compilateur avec LLVM 23.1.8.
- `make llvm-native-check` réussi, incluant comportement objet optimisé,
  tests de globaux scalaires et de boucles `while`/range avec `break`/`continue`
  aux six niveaux d’optimisation, formats d’artefacts et diagnostics pour les
  cas non abaissés.
- `make llvm-debug-check` réussi: DWARF vérifié, symboles LLDB et édition de
  liens AOT validés; GDB absent sur cet hôte.
- `bash installer/tests/run.sh` réussi: 22 contrôles, parsing PowerShell,
  détection LLVM et scripts de paquets locaux.
- `sh tests/cli/run .bin/vittec` réussi.
- Pilote `vitte build` sur le programme LLVM minimal réussi.
- Benchmark LLVM à une itération et validation de syntaxe des scripts modifiés
  réussis.
- L’installateur Windows et le paquet macOS Universal 2 ne peuvent pas être
  qualifiés sur cette machine.

## Limites bloquantes

La tranche LLVM ne couvre pas encore les pointeurs généraux, agrégats, globaux
non initialisés ou agrégés, boucles sur tableaux/itérateurs, boucles qui
retournent une valeur, toutes les conversions ni l’ensemble des appels runtime.
La suite standard-library complète échoue actuellement sur ces fonctions
absentes. L’ABI agrégée, les bibliothèques complètes, le LTO, ThinLTO, PGO, JIT,
la compilation incrémentale multi-module et la compilation croisée exécutable
restent à valider.

LLVM 23.1.8 est la seule version vérifiée. Le build Linux n’a pas été exécuté
sur un hôte Linux dans cette passe; la matrice cible distingue l’émission
objet, l’édition de liens, le runtime et l’exécution. Le support Windows natif
est désactivé jusqu’à un build LLVM Windows et des essais natifs.

## Distribution

Les scripts Linux et macOS sélectionnent LLVM 23.1.8 ou plus récent et ne
récupèrent pas le projet LLVM complet. La configuration Debian/Ubuntu installe
les paquets LLVM depuis le dépôt signé officiel `apt.llvm.org`. Les taps
Homebrew et MacPorts sont dans des dépôts séparés et nécessitent leur propre
migration. La génération d’un paquet Universal 2 demande des outils LLVM
arm64 et x86_64 de même version.

## Suite de travail

1. Étendre le lowering aux pointeurs, agrégats, appels runtime et boucles sur
   tableaux/itérateurs avec tests de comportement.
2. Ajouter des tests ABI Vitte/C, erreurs de lowering et vérification LLVM pour
   chaque famille de types.
3. Définir HIR et MIR seulement après avoir nommé les transformations qui en
   ont besoin; garder l’analyse sémantique indépendante de LLVM.
4. Construire la matrice de versions et de cibles sur des runners réels.
5. Porter les systèmes de distribution externes et réactiver les workflows de
   publication après validation complète des paquets.
