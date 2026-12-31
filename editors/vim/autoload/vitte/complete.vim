" SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
" VITTEFOUNDATION PUBLIC LICENSE
" Version 1.0 — 2026
" Copyright (C) 2026 VitteFoundation
" https://vitte-lang.org/

" Keyword and buffer identifier completion from Vitte's current vocabulary.
function! vitte#complete#Complete(findstart, base) abort
  if a:findstart
    let l:start = col('.') - 1
    let l:line = getline('.')
    while l:start > 0 && l:line[l:start - 1] =~# '[A-Za-z0-9_]'
      let l:start -= 1
    endwhile
    return l:start
  endif
  let l:words = split('abort align alloc and append as assert bool break case const continue def defer delete done elif else enum export extern f32 f64 false fn for free i16 i32 i64 i8 if in insert int is len let match mut never nomem not null nullable opaque or println printn proc return rune static str struct switch true type u16 u32 u64 u8 uint uintptr union use vaarg vaend valist vastart void while yield _ Bool String Unit size i32 i64 u32 u64 f32 f64 true false null')
  for l:line in getline(1, '$')
    call extend(l:words, split(substitute(l:line, '[^A-Za-z0-9_]', ' ', 'g')))
  endfor
  return filter(uniq(sort(l:words)), 'stridx(v:val, a:base) == 0')
endfunction
