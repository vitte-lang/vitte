" SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
" VITTEFOUNDATION PUBLIC LICENSE
" Version 1.0 — 2026
" Copyright (C) 2026 VitteFoundation
" https://vitte-lang.org/

" Vim compiler integration for vitte's human diagnostic format.
if exists("current_compiler")
  finish
endif
let current_compiler = "vitte"

if exists(":CompilerSet") != 2
  command -nargs=* CompilerSet setlocal <args>
endif

let &l:makeprg = shellescape(get(g:, 'vitte_binary', 'vitte')) . ' check ' . shellescape(expand('%:p'))
let &l:errorformat = '%E%f:%l:%c: error: %m,%W%f:%l:%c: warning: %m,%I%f:%l:%c: note: %m,%I%f:%l:%c: help: %m,%-G%.%#'
if exists('+makeencoding')
  CompilerSet makeencoding=utf-8
endif

function! s:VitteMake(open_mode) abort
  if &l:modified
    silent update
  endif
  let &l:makeprg = shellescape(get(g:, 'vitte_binary', 'vitte')) . ' check ' . shellescape(expand('%:p'))
  silent make!
  if a:open_mode ==# 'window'
    cwindow
  elseif a:open_mode ==# 'open'
    copen
  elseif a:open_mode ==# 'close'
    cclose
  endif
endfunction

function! s:VitteNext() abort
  try
    cnext
  catch /^Vim\%((\a\+)\)\=:E/
    echohl WarningMsg
    echomsg 'No next Vitte diagnostic'
    echohl None
  endtry
endfunction

function! s:VittePrevious() abort
  try
    cprevious
  catch /^Vim\%((\a\+)\)\=:E/
    echohl WarningMsg
    echomsg 'No previous Vitte diagnostic'
    echohl None
  endtry
endfunction

if !exists(':VitteCheck')
  command -buffer VitteCheck call <SID>VitteMake('window')
endif
if !exists(':VitteCheckOpen')
  command -buffer VitteCheckOpen call <SID>VitteMake('open')
endif
if !exists(':VitteCheckClose')
  command -buffer VitteCheckClose call <SID>VitteMake('close')
endif
if !exists(':VitteNextError')
  command -buffer VitteNextError call <SID>VitteNext()
endif
if !exists(':VittePreviousError')
  command -buffer VittePreviousError call <SID>VittePrevious()
endif
if !exists(':VitteErrors')
  command -buffer VitteErrors copen
endif
if !exists(':VitteErrorsClose')
  command -buffer VitteErrorsClose cclose
endif
