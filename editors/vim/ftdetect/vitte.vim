" Filetype detection for Vitte source and library files.
augroup vitte_filetype_detection
  autocmd!
  autocmd BufRead,BufNewFile *.vit setfiletype vitte
  autocmd BufRead,BufNewFile *.vitl setfiletype vitte
augroup END
