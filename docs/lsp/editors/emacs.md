# Emacs

Configure Eglot to run `vitte-lsp --stdio` for the Vitte major mode. An actual
Emacs/Eglot/Flymake session was exercised on macOS Apple Silicon; Flymake
received compiler diagnostic `E0501`. The automated protocol test repeats this
client smoke test when Emacs with Eglot is installed. Other Emacs versions and
`lsp-mode` have not been independently tested.
