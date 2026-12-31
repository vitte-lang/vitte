" SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
" VITTEFOUNDATION PUBLIC LICENSE
" Version 1.0 — 2026
" Copyright (C) 2026 VitteFoundation
" https://vitte-lang.org/

" Buffer-local Vitte editor settings and commands.
if exists('b:did_ftplugin') | finish | endif
let b:did_ftplugin = 1
setlocal shiftwidth=4 tabstop=4 softtabstop=4 expandtab autoindent nosmartindent
setlocal commentstring=#\ %s comments=:#
setlocal suffixesadd=.vit,.vitl
setlocal textwidth=0 formatoptions-=t formatoptions+=cro
let b:vitte_editor = get(g:, 'vitte_editor', fnamemodify(expand('<sfile>:p'), ':h:h:h') . '/vitte-editor')
if !filereadable(b:vitte_editor) | let b:vitte_editor = 'vitte-editor' | endif
let &l:formatprg = get(g:, 'vitte_formatprg', shellescape(b:vitte_editor) . ' format -')
if exists(':compiler') == 2 | silent! compiler vitte | endif
setlocal path+=. path+=src path+=std
setlocal iskeyword+=_
if exists('+completeopt') | setlocal completeopt=menu,menuone,noselect | endif
setlocal omnifunc=vitte#complete#Complete
setlocal complete-=i complete+=.,w,b,u,t
setlocal include=^\s*#import\s*<
setlocal define=^\s*\%(proc\|struct\)\s\+
command! -buffer VitteFormat call vitte#Format(0)
command! -buffer VitteFormatWrite call vitte#Format(1)
command! -buffer VitteCheck call vitte#Run('check')
command! -buffer VitteBuild call vitte#Run('build')
command! -buffer VitteRun call vitte#Run('run')
command! -buffer VitteEmitIR call vitte#Run('emit-ir')
command! -buffer VitteSymbols call vitte#Run('symbols')
command! -buffer VitteTags call vitte#Tags()
let b:undo_ftplugin = 'setlocal shiftwidth< tabstop< softtabstop< expandtab< autoindent< nosmartindent< commentstring< comments< suffixesadd< textwidth< formatoptions< formatprg< makeprg< errorformat< makeencoding< path< iskeyword< completeopt< complete< omnifunc< include< define<'
let b:undo_ftplugin .= ' | silent! delcommand VitteFormat | silent! delcommand VitteFormatWrite | silent! delcommand VitteCheck | silent! delcommand VitteBuild | silent! delcommand VitteRun | silent! delcommand VitteEmitIR | silent! delcommand VitteSymbols | silent! delcommand VitteTags | unlet! b:vitte_editor b:current_compiler'
