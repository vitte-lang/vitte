# Installateur Windows de Vitte

## État actuel

Le dépôt ne contient pas de `vittec.exe` Windows construit et validé. Sans
payload natif, `install.ps1`, `update.ps1` et `repair.ps1` diagnostiquent la
machine puis s'arrêtent avec le code `3`, sans installer de logiciel ni
modifier PATH ou le registre. `install.ps1 -Payload <répertoire>` et
`update.ps1 -Payload <répertoire>` peuvent installer ou mettre à jour un
payload x64 préalablement validé. Ils refusent les fichiers non suivis ou
modifiés; l'installation PowerShell restaure ses fichiers et réglages en cas
d'échec. `repair.ps1` reste bloqué jusqu'à validation d'une réparation qui
préserve les fichiers modifiés.

Le build de paquet exige une validation Windows native externe. Il n'existe
actuellement aucun payload permettant de produire honnêtement un installateur
ou une archive exécutable.

Le manifeste `manifest.json` décrit cet état de capacité; ce n'est pas le
manifeste d'une installation. Les outils détectés (WinGet, Chocolatey, Scoop
et MSYS2/Pacman, Git, compilateur C, Make, assembleur, éditeur de liens, QBE et
UCRT) sont rapportés sans installer de dépendances redondantes. Aucun gestionnaire
de paquets n'est lancé tant qu'une chaîne de compilation Windows complète n'est
pas validée.

## Limites techniques et backend Windows

- `src/main.c` et `src/util.c` utilisent notamment `getopt`, `fmemopen`,
  `fstat`, `fileno`, `isatty` et `unistd.h`. Ces API ne sont pas disponibles de
  façon portable sur les toolchains Windows et n'ont pas de port Windows testé.
- Le serveur LSP natif utilise aussi `fork`, `exec`, `poll` et les descripteurs
  POSIX. Aucun `vitte-lsp.exe` n'est construit ou inclus dans les payloads
  Windows ; exécuter le serveur Linux sous WSL reste une intégration Linux.
- Le Makefile et les commandes de compilation reposent sur des outils et des
  recettes de type Unix. `scripts/vitte` est un pilote Bash et n'est pas un
  point d'entrée natif PowerShell.
- Le pilote ne sélectionne aucun target Windows. Il faut définir une cible
  Vitte et une configuration de compilation Windows cohérentes avec QBE, le
  compilateur C, l'assembleur et l'éditeur de liens.
- Le code de recherche des modules `.vitl` construit des chemins avec `/` et
  découpe `VITTE_PATH` sur `:`. Sous Windows, `:` est aussi le séparateur des
  lecteurs et le séparateur usuel de PATH est `;`; les imports ne sont donc pas
  validés pour des chemins Windows.
- QBE 1.3 sait émettre de l'assembleur x86_64 avec la convention ABI Windows
  (`amd64_win`). Cette capacité ne produit pas un fichier objet PE/COFF et ne
  valide ni l'assembleur MinGW, ni le linker, ni les appels externes, ni
  l'exécution. La sortie QBE est en syntaxe AT&T. L'upstream recommande un
  assembleur MinGW pour cette cible et indique ne pas avoir essayé QBE sous
  Windows ([notes de QBE 1.3](https://c9x.me/compile/release/qbe-1.3.html)).
- Le runtime C inclut quelques adaptations `_WIN32`, mais cela ne couvre pas
  le pilote, le compilateur, les imports de modules ou la chaîne PE/COFF
  complète.
- Le code QBE ne fournit actuellement pas de cible Vitte Windows validée pour
  ARM64 ou x86. Le seul target repéré est `amd64_win`.

Un port natif devra au minimum remplacer ou abstraire les API POSIX du
compilateur, fournir un pilote Windows, définir le target Windows et sa
convention d'appel, corriger la gestion des chemins et imports, compiler le
runtime avec une toolchain choisie, puis tester l'assemblage AT&T, la production
d'objets PE/COFF, le linkage, les appels externes et l'exécution sur chaque
architecture annoncée. Ces travaux touchent le compilateur et sont donc hors
de la portée des seuls installateurs.

En conséquence, les étapes de déploiement restent à implémenter après ce port:
construction et copie de `vittec.exe`, du runtime et des modules `.vitl`,
installation de QBE/outils avec versions et noms de paquets validés, génération
du manifeste d'installation Windows, ajout/suppression de PATH et de l'entrée
Applications installées, mise à jour/réparation avec rollback, et essais de
compilation/imports/mémoire/appels externes/linker sur de vrais exécutables.
Les sources du packager n'ajoutent aucune cible au compilateur. Elles refusent
de générer des paquets tant qu'un payload Windows x64, son exécutable PE/COFF,
QBE, tous les `.vitl`, les licences et un rapport d'essais natifs complets ne
sont pas fournis. Le JSON d'essais est une entrée de build, pas une attestation
cryptographique: le workflow qui le produit doit réellement compiler et
exécuter les essais déclarés.

## Alternative WSL2

WSL2 exécute la version Linux de Vitte dans une distribution Linux. Cela produit
des exécutables Linux ELF dans l'environnement WSL; ce n'est ni une compilation
native Windows ni la production d'un fichier `.exe`.

```powershell
wsl --list --verbose
```

Dans un shell Ubuntu WSL2 :

```sh
git clone https://github.com/vitte-lang/vitte-core.git ~/src/vitte-core
cd ~/src/vitte-core
bash installer/linux/install.sh --user
```

## Commandes PowerShell

Depuis `installer/windows/` :

```powershell
.\install.ps1                                      # diagnostic; code 3 sans payload natif
.\install.ps1 -Payload .\dist\windows\payload -User
.\install.ps1 -Payload .\dist\windows\payload -User -Yes -Silent
.\install.ps1 -Payload .\dist\windows\payload -System -Yes
.\install.ps1 -Payload .\dist\windows\payload -Prefix 'D:\Outils\Vitté' -DryRun
.\update.ps1 -Payload .\dist\windows\payload -Prefix "$env:LOCALAPPDATA\Programs\Vitte" -User
.\dependencies.ps1            # détecter les outils présents
.\verify.ps1 -ManifestOnly -Prefix 'C:\chemin\Vitte'
.\update.ps1 -DryRun
.\repair.ps1 -DryRun
.\uninstall.ps1 -Prefix 'C:\chemin\Vitte' -DryRun
```

`-Offline`, `-Silent`, `-Yes`, `-DryRun` et `-LogPath` sont acceptés par les
commandes concernées. `-Silent` exige `-Yes` pour une désinstallation réelle.
`-Complete` à la désinstallation demande séparément le nettoyage des dossiers
de configuration vides de l'utilisateur courant; tout dossier de configuration
non vide (qui peut contenir des projets) est conservé. Les projets et fichiers
personnels dans le préfixe sont aussi conservés. Une installation système requiert
l'élévation uniquement lorsqu'une opération réelle en a besoin. L'installateur
PowerShell ne télécharge aucun fichier; `-Payload` désigne un staging local déjà
validé.

Codes de sortie : `0` opération de diagnostic ou vérification réussie, `1`
erreur d'entrée ou d'opération, `2` hôte non Windows, `3` fonctionnalité native
non prise en charge ou vérification complète impossible.

## Matrice d'évaluation et de tests

La compatibilité de l'installateur-script (analyse PowerShell, détection et
gestion sûre de manifeste) est distincte de celle du compilateur natif.
Le workflow GitHub Actions est configuré pour tester Windows Server 2022 et
2025 avec Windows PowerShell 5.1 et PowerShell 7. Il n'a pas encore fourni de
résultat dans cette validation: aucune plateforme Windows n'est donc déclarée
testée ou partiellement compatible à ce stade. Les labels `windows-2022` et
`windows-2025` désignent les images x64 Windows Server 2022 et 2025 publiées
par [GitHub Actions pour Server 2022](https://github.com/actions/runner-images/blob/main/images/windows/Windows2022-Readme.md)
et [Server 2025](https://github.com/actions/runner-images/blob/main/images/windows/Windows2025-Readme.md).

| Plateforme | Installateur PowerShell | Compilation/exécution Vitte native | État déclaré |
| --- | --- | --- | --- |
| Windows 10, x86_64 | Conçu pour 5.1 et 7; pas de VM locale dans cette validation | Bloquée par les API POSIX et l'absence de port/build natif validé | Non testée; compilateur non pris en charge |
| Windows 11, x86_64 | Conçu pour 5.1 et 7; pas de VM locale dans cette validation | Même blocage | Non testée; compilateur non pris en charge |
| Server 2016, x86_64 | Non testée sur cette version | Même blocage | Non testée; compilateur non pris en charge |
| Server 2019, x86_64 | Non testée sur cette version | Même blocage | Non testée; compilateur non pris en charge |
| Server 2022, x86_64 | Tests CI configurés; résultat en attente | Aucun binaire Vitte natif | Non testée |
| Server 2025, x86_64 | Tests CI configurés; résultat en attente | Aucun binaire Vitte natif | Non testée |
| Windows Server Core | Non testé séparément; scripts CLI sans interface graphique | Même blocage | Non testée; compilateur non pris en charge |
| Windows ARM64 | Détection conçue; pas de CI ARM64 | Aucun target QBE/Vitte natif validé | Incompatible pour le compilateur actuel |
| Windows x86 (32 bits) | Détection conçue; pas de CI x86 | Aucun target QBE/Vitte natif validé | Incompatible pour le compilateur actuel |
| PowerShell 5.1 | Tests CI configurés; résultat en attente | Ne rend pas le compilateur natif | Non testée |
| PowerShell 7+ | Tests CI configurés; résultat en attente | Ne rend pas le compilateur natif | Non testée |

À ce jour, aucune plateforme ne peut être déclarée compatible pour installer,
compiler et exécuter Vitte comme programme Windows natif. Le test du PE/COFF,
des imports, de la mémoire, des appels externes, de la mise à jour et de la
réparation du compilateur est bloqué jusqu'au port natif. La désinstallation de
fichiers décrits par un manifeste peut être testée indépendamment dans un
préfixe temporaire.

## Packaging Windows

Les sources de packaging ne créent des artefacts qu'après la création d'un
payload natif réellement testé. Les scripts ne téléchargent pas le compilateur,
QBE, un toolchain ou l'outillage de packaging. Ils vérifient le PE x64, les
sommes du manifeste, les modules `.vitl`, QBE `amd64_win` et un rapport
`windows-validation.json` couvrant l'assembleur PE/COFF, le linker, l'exécution,
les imports, la mémoire et les appels externes.

Créer le payload depuis les sorties d'un build natif Windows x64 :

```powershell
.\installer\windows\portable\build.ps1 -BuildRoot .\out\windows-x64
```

`BuildRoot` doit fournir `bin\vittec.exe`, `bin\vitte.ps1`, `bin\qbe.exe`,
`windows-validation.json` et `licenses\QBE-LICENSE`. Le script ajoute les
modules, le runtime, les documents, les exemples, les licences Vitte et les
scripts PowerShell depuis le dépôt, découvre tous les `.vitl`, puis vérifie
les fichiers avant de publier le staging dans `dist\windows\payload`. Il
ajoute aussi une archive ZIP des sources suivies exactement au commit déclaré
par le build natif; le dépôt doit être propre et l'archive correspondante est
incluse dans chaque format.
Le staging vérifie seulement la présence de `QBE-LICENSE`; l'équipe de release
doit confirmer qu'il s'agit bien de la licence du QBE exact redistribué.

Le rapport fourni par le build natif suit ce contrat (les `true` doivent venir
d'essais exécutés, pas de cases cochées manuellement) :

```json
{
  "schema_version": 1,
  "product": "Vitte",
  "version": "1.0_12.2026",
  "source_revision": "<40-character Git commit SHA>",
  "architecture": "x86_64",
  "native_windows": true,
  "qbe_target": "amd64_win",
  "checks": {
    "compiler_starts": true,
    "qbe_emits_amd64_win_assembly": true,
    "assembler_generates_pe_coff_objects": true,
    "linker_generates_pe": true,
    "generated_executable_runs": true,
    "module_imports": true,
    "memory_runtime": true,
    "external_calls": true
  }
}
```

Le versionnement est lu dans `VERSION`; l'exemple ci-dessous construit le nom
de release sans figer la version :

```powershell
$version = (Get-Content -LiteralPath .\VERSION -Raw).Trim()
$releaseBase = "https://github.com/vitte-lang/vitte-core/releases/download/v$version"
.\installer\windows\packaging\build-all.ps1 `
  -StageRoot .\dist\windows\payload `
  -OutputDirectory .\dist\windows `
  -SourceRoot . `
  -ReleaseBaseUrl $releaseBase
```

Ce build cible seulement Windows x64 et prépare :

| Sortie | Source / outil | Limite actuelle |
| --- | --- | --- |
| Installateur GUI `.exe` | NSIS Unicode, `nsis\vitte.nsi`, `components.nsh` et l'icône multi-résolution `nsis\resources\vitte.ico` issue du logo du dépôt | Aucun artefact tant que le payload manque |
| `.msi` | WiX CLI 5.0.2 et extension UI 5.0.2 | Aucun artefact tant que le payload manque; voir la limite de désinstallation |
| `.zip` portable | Archive x64 sans PATH ni registre | Dépendances natives éventuelles restent externes |
| Installateur `.ps1` | `install.ps1 -Payload DIR`; validation, PATH, manifeste et rollback | N'installe aucun toolchain partagé |
| WinGet | Manifeste multi-fichier et SHA-256 des véritables `.exe`/`.msi` | Généré seulement avec trois vrais paquets et leur URL de release exacte |
| Chocolatey `.nupkg` | `choco pack`, téléchargement HTTPS de l'installateur avec SHA-256 | `choco` requis; paquets créés seulement après build réel |
| Scoop `.json` | Manifeste portable fondé sur le SHA-256 du ZIP | Généré seulement avec un ZIP réel |
| MSIX | Non généré | Identité éditeur, certificat de signature de confiance et contrat de déploiement/test absents |

Une fois les fichiers produits, l'installateur NSIS accepte `/S` pour le mode
silencieux; le MSI s'installe avec `msiexec /i Vitte-<version>-x64.msi /qn
/norestart /l*v install.log`. Le ZIP s'extrait sans inscrire PATH ou registre.
Le MSI se répare via `msiexec /fomus Vitte-<version>-x64.msi /qn /l*v
repair.log` et se retire via `msiexec /x Vitte-<version>-x64.msi /qn
/norestart /l*v uninstall.log`.

Le `.msi` utilise les composants Windows Installer pour les fichiers et PATH.
À la différence du désinstalleur PowerShell checksum-aware, Windows Installer
ne fournit pas ici une garantie par SHA-256 pour préserver un fichier de
composant modifié par l'utilisateur. Ne placez pas de projets dans le répertoire
du produit; cette limitation doit être résolue avant de présenter le MSI comme
un désinstalleur protégeant les modifications. Les fichiers inconnus non
enregistrés comme composants restent hors du manifeste MSI.

`ReleaseBaseUrl` doit identifier exactement `v<version>` (ou `<version>`) sur
le dépôt officiel ou le répertoire de téléchargement officiel. Les empreintes
WinGet/Chocolatey/Scoop sont calculées sur les artefacts compilés, jamais
inventées. `-Sign -CertificateThumbprint <empreinte>` active Authenticode avec
un certificat code-signing valide; aucun certificat fictif n'est créé. Les
scripts refusent d'écraser les sorties existantes. MSIX reste désactivé tant
que l'identité de publication et la signature requise ne sont pas établies.

Le workflow `.github/workflows/installer-windows.yml` exécute les tests de
scripts sous Windows Server 2022/2025 avec Windows PowerShell et PowerShell 7.
Son exécution manuelle peut récupérer un artefact de payload fourni par un run
ID de build natif, puis créer les paquets. Le dépôt n'a pas encore ce job de
compilation Windows du backend, donc le job de packaging échouera sans un
artefact externe conforme. Les sources NSIS/WiX et les manifestes ne valident
pas à eux seuls que Windows est compatible.

WiX est un outil externe de build, jamais intégré au produit. Le build attend
WiX 5.0.2 et son extension UI exactement à cette version; l'équipe qui s'en
sert doit aussi vérifier les conditions de distribution et de maintenance
applicables à son usage.

## Sécurité et propriété des fichiers

L'installateur ne change pas la politique PowerShell globale, ne désactive pas
les protections Windows, n'installe pas de dépendances partagées et ne lance
pas de téléchargement. Les chemins de manifeste sont limités au préfixe, les
liens/reparse points sont refusés et la désinstallation préserve les fichiers
modifiés ou dont le checksum ne correspond plus. Le manifeste local n'est pas
signé; protégez les droits d'écriture du répertoire d'installation. Le mode
simulation n'écrit pas de journal ni de fichier d'installation.
