" Four-space significant indentation for Vitte.
if exists("b:did_indent") | finish | endif
let b:did_indent = 1
setlocal shiftwidth=4 tabstop=4 softtabstop=4 expandtab autoindent
setlocal indentexpr=GetVitteIndent()
setlocal indentkeys=0=elif,0=else,o,O
let b:undo_indent = "setlocal shiftwidth< tabstop< softtabstop< expandtab< autoindent< indentexpr< indentkeys<"

function! GetVitteIndent() abort
  let l:current = getline(v:lnum)
  let l:previous = prevnonblank(v:lnum - 1)
  if l:previous == 0 | return 0 | endif
  let l:base = indent(l:previous)
  let l:text = substitute(getline(l:previous), '\s*#.*$', '', '')
  if l:current =~# '^\s*\%(elif\>\|else\>\)'
    return max([0, l:base - shiftwidth()])
  endif
  if l:text =~# '^\s*\%(proc\>\|struct\>\|if\>\|elif\>\|else\>\|while\>\|for\>\)'
    return l:base + shiftwidth()
  endif
  return l:base
endfunction
