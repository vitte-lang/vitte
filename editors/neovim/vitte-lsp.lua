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
