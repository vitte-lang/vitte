---
title: Objectifs de performance de Vitte
description: Seuils mesurables pour le compilateur, les requêtes éditeur, l'incrémental et la mémoire.
permalink: /performance-targets/
section: Performance
section_url: /benchmarks/
---

# Objectifs de performance de Vitte

Ces seuils sont des objectifs à vérifier. Ils ne décrivent pas des garanties de
performance déjà acquises. Un objectif est considéré atteint seulement si un
rapport reproductible conserve les échantillons bruts, décrit l'hôte, la cible,
LLVM, le compilateur, les options et les entrées, puis satisfait le seuil sur
les percentiles annoncés.

## Protocole de mesure

La suite de référence se lance avec `make benchmark-industrial`. Elle conserve
P50, P95, P99 et les valeurs brutes. Pour les seuils de latence, le critère
principal est P95 sur au moins 100 requêtes mesurées après échauffement. Les
mesures d'un hôte ne sont comparées qu'à des mesures du même hôte et de la même
charge. Les rapports et leur méthode sont décrits dans
[`benchmarks/compiler/README.md`](https://github.com/vitte-lang/vitte/blob/main/benchmarks/compiler/README.md).

Les mesures du 30 décembre 2026 proviennent d'un Apple M4, macOS 25.6, avec
101 échantillons mesurés et un échauffement. Elles portent sur de petites
fixtures. Elles servent de point de départ local, pas de résultat portable ni
de preuve pour un grand espace de travail. Le dernier rapport, qui comprend
completion et le contrôle des compteurs LSP, est
[`after-2026-12-30-macos-arm64-objectives.json`](https://github.com/vitte-lang/vitte/blob/main/benchmarks/compiler/results/after-2026-12-30-macos-arm64-objectives.json).

## Cibles et état des preuves

| Domaine | Objectif mesurable | Mesure actuelle | État |
| --- | --- | --- | --- |
| Hover avec analyse résidente | P95 inférieur à 1 ms sur document ouvert et déjà analysé | P50 0,062 ms, P95 0,074 ms, P99 0,095 ms sur un document synthétique à une déclaration | Atteint sur cette fixture et cet hôte seulement |
| Hover après préindexation | P95 inférieur à 10 ms sur un espace de travail de référence préindexé | Le rapport mesure le hover sur un seul document. Il ne mesure pas un index de grand espace de travail. | Non établi à l'échelle du workspace |
| Completion après préindexation | P95 inférieur à 50 ms, avec une liste de symboles validée | P50 0,054 ms, P95 0,062 ms, P99 0,064 ms sur le même document résident; le runner vérifie que l'élément `answer` est présent. | Atteint sur cette fixture; cible workspace non établie |
| Analyses redondantes | Zéro analyse ou lancement de `vittec` par hover/completion dans une session persistante | Le rapport enregistre `analysisRunsBefore = analysisRunsAfter = 1` pendant 204 requêtes sémantiques. Les handlers lisent l'analyse du document. | Invariant vérifié pour ces requêtes |
| Mémoire évitable | Réduire d'au moins 10 % le P99 RSS des fixtures fixes par rapport à la mesure de référence du même hôte, sans changement de sortie; après 1 000 requêtes répétées, P99 RSS des 100 dernières doit rester à moins de 5 % de celui des requêtes 101 à 200. | P99 du frontend: 21,87 MB; P99 du processus de compilation native: 41,29 MB. Le RSS LSP n'est pas encore mesuré; aucun cycle long de requêtes n'est enregistré. | Objectif fixé; réduction et stabilité LSP non mesurées |
| Compilation incrémentale | Avec 100, 1 000 puis 10 000 modules, mesurer 0, 1, 5 et 20 % de modifications. Pour un nombre fixe de modules touchés et une fermeture de dépendances fixe, multiplier par 10 les modules indépendants doit multiplier le P95 incrémental par moins de 2. | Sur la fixture courante: aucun changement P50 8,799 ms; édition locale P50 13,985 ms; compilation complète P50 99,784 ms. Pas de courbe en fonction de la taille du projet. | Avantage mesuré sur cette fixture; proportionnalité non établie |
| Génération native compétitive | Comparer l'exécution médiane à un programme C équivalent compilé par Clang sur le même hôte, triple, runtime et niveau d'optimisation; objectif initial: au plus 1,10× le temps médian de C sur les charges compatibles. | Génération native LLVM P50 1,084 ms à `-O2`; le temps d'exécution existant inclut le démarrage du processus et n'a pas de témoin C équivalent. | Non établi |
| Optimisations LLVM exploitables | Vérifier les IR; comparer `-O0`, `-O2` et `-O3` en correction, temps d'exécution, taille et temps de compilation. Les options doivent correspondre aux pipelines LLVM annoncés. | L'optimisation et la vérification LLVM à `-O2` prennent P50 1,261 ms sur la petite fixture. Le rapport courant n'est pas une comparaison entre niveaux et ne prouve pas la compétitivité du code produit. | Pipeline mesuré; couverture comparative incomplète |
| Latence d'édition | Suivre P50/P95/P99 de changement et diagnostics sur le serveur réutilisé; réduire les queues longues sans supprimer de diagnostics. | `didChange` plus diagnostics: P50 9,506 ms, P95 125,435 ms, P99 126,093 ms sur le relevé d'objectifs. | Queue longue observée; cause à isoler |

Les valeurs RSS sont des high-water marks du processus, pas des mesures de
mémoire vivante isolée. Elles ne permettent pas, à elles seules, d'attribuer la
mémoire au frontend ou à LLVM. Les objectifs de réduction doivent donc
s'accompagner des mêmes fixtures et mesures de phases.

## Interprétation et suites de mesure

Le hover mesuré est une requête chaude sur un document dont le serveur garde
l'analyse sémantique. Il ne s'agit pas d'un cache de réponse par position. Le
code du handler `hover_request` ne lance pas `run_compiler`; l'analyse externe
est déclenchée par le chemin d'analyse et de publication des documents. Le
runner contrôle aussi que le compteur public `analysisRuns` reste fixe pendant
les requêtes hover et completion.

Les résultats de compilation incrémentale sont prometteurs sur la petite
fixture: l'édition locale coûte environ 13 % d'une compilation complète en
temps mural médian. Cela ne montre pas encore comment le coût évolue avec le
graphe des modules. Il faut relever des projets synthétiques croissants avec
des changements de taille contrôlée avant de conclure à une complexité
proportionnelle.

La comparaison native requiert un témoin C sémantiquement équivalent et une
mesure d'exécution qui retire le coût de lancement. Tant que ce témoin n'existe
pas, les temps LLVM de génération et d'optimisation ne suffisent pas à
qualifier le code natif de compétitif. Les mesures sur Raspberry Pi 3B+, Xeon
anciens, Intel Mac, i386 Linux et ARM64 Linux restent à collecter séparément.
