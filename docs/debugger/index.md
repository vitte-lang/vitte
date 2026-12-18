# Débogage natif de Vitte

Vitte fournit `vitte-dbg`, un lanceur C qui ouvre un programme natif avec GDB
ou LLDB lorsqu'ils sont déjà installés. Il peut aussi démarrer l'adaptateur
LLDB DAP installé sur la machine.

```sh
vitte-dbg --list-backends
vitte debug ./build/program
vitte debug --backend lldb ./build/program
vitte debug ./main.vit -- 'argument with spaces'
vitte debug --dap
```

Pour un fichier `.vit`, `vitte debug` compile dans un répertoire temporaire,
puis lance le débogueur natif. Le backend peut arrêter l'exécution sur les
symboles natifs comme `main` et afficher l'assembleur. Le compilateur n'émet
pas encore une unité DWARF complète : les arrêts par fichier/ligne, les
variables Vitte et les expressions ne sont donc pas disponibles. Le lanceur
le signale avant de démarrer le backend. Pour DAP, compilez d'abord avec
`vitte build -g1`, puis configurez un client DAP avec `vitte-dbg --dap` comme
commande de l'adaptateur. Cette commande transmet le protocole à LLDB DAP et
ne choisit pas elle-même le programme.

La chaîne DAP a été vérifiée sur macOS ARM64 : lancement d'un programme Vitte,
résolution et déclenchement d'un point d'arrêt source, puis récupération de la
frame `add`. Les variables locales Vitte restent indisponibles, car le
compilateur n'émet pas encore leurs types ni leurs emplacements DWARF.

Consultez [DAP](dap.md) et [DEBUGGER_SYSTEM.md](../../DEBUGGER_SYSTEM.md) pour
l'architecture, les résultats observés et les limitations.
