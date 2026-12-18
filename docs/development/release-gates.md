# Reproduire les gates de release

## Prérequis

| Outil | Version requise | Usage |
| --- | --- | --- |
| GNU Make | 3.81 ou ultérieur | Construction du compilateur C17 et cibles de vérification. BSD Make ne convient pas. |
| GCC ou Clang | GCC 8+ ou Clang 6+, avec `-std=c17` et les avertissements stricts du Makefile | Compilateur, fixtures générées et runtime C. |
| Python | 3.11 ou ultérieur | Gates de test, manifests et scripts de release; `tomllib` est requis. |
| Git | 2.x | Checkout, identité du commit et archive source `git archive`. |
| Ruby | Ruby 3.x | Vérification des exemples de documentation. |
| Clang | Clang 6+ | Analyse statique `clang --analyze`; installer séparément si GCC construit le compilateur. |

La matrice native de CI utilise Ubuntu 24.04 avec GCC via `cc`, macOS 15 arm64 avec Apple Clang fourni par Xcode, et Windows Server 2025 x86_64 avec GCC MinGW-w64 dans MSYS2 UCRT64. Aucune autre combinaison n’est une cible de release 0.1.1. Les workflows épinglent Python 3.11 pour Linux/macOS et Ruby 3.3 pour les exemples; les versions exactes de GCC, Apple Clang, GNU Make et des paquets MSYS2 ne sont pas encore verrouillées. `make toolchain-info` écrit les versions effectives du compilateur C, Clang si présent, Make, Python, Ruby et Git dans le journal CI. Pour reproduire un run précis, utilisez la même image runner et comparez ce relevé avant le build.

Les outils de packaging doivent être installés sur l’hôte concerné : Linux a besoin de `dpkg-deb`, `ar`, `tar`, `gzip` et `bsdtar`; macOS utilise `pkgbuild`, `productbuild`, `pkgutil`, `hdiutil` et `lipo`; Windows/MSYS2 utilise NSIS (`makensis`), `tar`, `gzip` et les outils MinGW-w64 UCRT64.

## Gate local complet

Depuis un clone propre, utilisez un répertoire de sortie neuf pour vérifier la build de publication.

```sh
make MODE=release BUILD=build/c17-release release-gates
```

`release-gates` construit le compilateur C17 en mode release et vérifie son identité, la compilation incrémentale, les exemples, les tests de charge, l’inventaire des paquets, l’analyse statique, les fuzzers et les builds ASan/UBSan. Les contrôles d’installation des paquets sont exécutés sur chaque plateforme de la matrice CI. Le job expérimental `compiler-selfhost` est non bloquant pour la publication; il conserve ses propres résultats sous `build/selfhost/evidence/`.

Les cibles utiles séparément sont :

```sh
make MODE=release bootstrap-check
make MODE=release test
make MODE=release test-runtime test-scale test-build-invalidation test-build-recovery
make MODE=release test-bootstrap-semantics test-bootstrap-regressions
make MODE=release test-packaging-matrix analyze-c17
make FUZZ_SECONDS=60 FUZZ_MEMORY_MIB=512 fuzz-continuous
make test-c17-sanitizers
```

Le fuzzing partage une limite de 60 secondes et 1 000 itérations par défaut. Les harnesses bornent leurs entrées; sur POSIX, chaque processus reçoit aussi une limite d’espace d’adressage de 512 MiB et les core dumps sont désactivés. Le test de source map génère au plus 128 entrées par cas. `test-scale` limite chaque invocation du compilateur à 180 secondes et à 4 GiB sur les hôtes POSIX; en release, il vérifie un fichier de 48 MiB, 10 000 déclarations, 1 000 blocs, une expression valide de 256 niveaux et le rejet propre d’une expression dépassant la limite de récursion. Sur Windows, les harnesses fuzz ont des tailles de données et un nombre d’itérations fixes; les tests de charge gardent des tailles d’entrée plafonnées et le même timeout.

## Paquets natifs

Les contrôles de paquets utilisent les plateformes et shells indiqués ci-dessus. Chaque job vérifie la compilation incrémentale avec le binaire C17 de publication, les sommes de contrôle et les manifestes des paquets. Après installation, il vérifie depuis un répertoire extérieur au checkout que `vitte` trouve et compile `core::num::checked`. La réinstallation et la désinstallation doivent préserver un fichier utilisateur sentinelle. Le paquet JSON public fait l’objet d’une étape distincte dans chaque job.

| Hôte | Gate |
| --- | --- |
| Ubuntu 24.04 | `VERSION=$(tr -d ' \t\r\n' < VERSION) ARCH=amd64 VITTE_BIN="$PWD/build/bin/vitte" scripts/build-linux-debs.sh`, puis `VERSION=$(tr -d ' \t\r\n' < VERSION) scripts/verify-installers.sh` et le job `native-package-install`. |
| macOS 15 arm64 | `VERSION=$(tr -d ' \t\r\n' < VERSION) ARCH=arm64 VITTE_BIN="$PWD/build/bin/vitte" scripts/build-macos-installers.sh`, puis vérification/installation `.pkg` et `.dmg` dans le job `native-package-install`. |
| Windows Server 2025, MSYS2 UCRT64 | `VERSION=$(tr -d ' \t\r\n' < VERSION) ARCH=amd64 VITTE_BIN="$PWD/build/bin/vitte.exe" WINDOWS_VITTE_EXE="$PWD/build/bin/vitte.exe" scripts/build-windows-installer.sh`, puis `scripts/verify-installers.sh` et le smoke PowerShell d’installation/désinstallation. |

La CI valide chaque cible lorsque sa build C17, ses vérifications incrémentales et ses contrôles d’installation passent. Le job `Release readiness` exige les résultats du compilateur, des paquets et de l’extension VS Code.

## Fixtures et triage des défauts

`src/tests/defect_regressions.json` relie chaque entrée C-01 à C-44 de l’audit à un fichier de fixture, un gate, une priorité et une issue. `make compiler-release-criteria` contrôle cette correspondance. Les entrées P0/P1 encore ouvertes doivent conserver une décision de release et un suivi explicite; elles bloquent la publication tant que leur décision ne change pas.
