-- SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
-- VITTEFOUNDATION PUBLIC LICENSE
-- Version 1.0 — 2026
-- Copyright (C) 2026 VitteFoundation
-- https://vitte-lang.org/

-- Neovim 0.11+. This config starts the installed native server over stdio.
vim.filetype.add({
    extension = {
        vit = "vitte",
        vitl = "vitte",
    },
})

vim.lsp.config("vitte", {
    cmd = { "vitte-lsp", "--stdio" },
    filetypes = { "vitte" },
    root_markers = { "vitte.toml", ".git" },
})

vim.lsp.enable("vitte")
