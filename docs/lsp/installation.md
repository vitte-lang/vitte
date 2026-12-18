# Installation

Build the server with the compiler:

```sh
make
./.bin/vitte-lsp --version
```

`make install` installs `vitte-lsp` beside `vitte` and `vittec`, the LSP
documentation below `share/doc/vitte/lsp/`, and editor resources below
`share/vitte/editors/`. The source installers stage and verify these files
through the same manifest as the rest of Vitte. They do not edit personal
editor settings or install extensions automatically. The executable needs a
matching `vittec`. Set `VITTEC` if the compiler is not on `PATH` or beside the
server. `VITTE_PATH` can add modules to the compiler's ordinary import search
path.

The source currently uses POSIX process and pipe APIs. Windows native builds
are not supported or validated. WSL can run the Linux server inside the Linux
environment, but that is not a Windows-native integration.
