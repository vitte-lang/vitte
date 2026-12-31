; SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
; VITTEFOUNDATION PUBLIC LICENSE
; Version 1.0 — 2026
; Copyright (C) 2026 VitteFoundation
; https://vitte-lang.org/

;;; vitte-mode.el --- Vitte major mode -*- lexical-binding: t; -*-

(require 'compile)
(require 'subr-x)

(defgroup vitte nil "Vitte language support." :group 'languages)
(declare-function vitte-indent-line "vitte-indent")

(defcustom vitte-binary (or (executable-find "vitte") "vitte")
  "Vitte driver used by compiler commands." :type 'string :group 'vitte)
(defcustom vitte-editor-binary
  (let ((bundled (expand-file-name "../vitte-editor" (file-name-directory (or load-file-name buffer-file-name)))))
    (if (file-exists-p bundled) bundled "vitte-editor"))
  "Path to the bundled Vitte editor helper." :type 'string :group 'vitte)

(defconst vitte-keywords
  '("abort" "align" "alloc" "and" "append" "as" "assert" "bool" "break" "case" "const" "continue" "def" "defer" "delete" "done" "elif" "else" "enum" "export" "extern" "f32" "f64" "false" "fn" "for" "free" "i16" "i32" "i64" "i8" "if" "in" "insert" "int" "is" "len" "let" "match" "mut" "never" "nomem" "not" "null" "nullable" "opaque" "or" "println" "printn" "proc" "return" "rune" "static" "str" "struct" "switch" "true" "type" "u16" "u32" "u64" "u8" "uint" "uintptr" "union" "use" "vaarg" "vaend" "valist" "vastart" "void" "while" "yield" "_"))
(defconst vitte-types '("Bool" "i8" "i16" "i32" "i64" "int" "u8" "u16" "u32" "u64" "uint" "uintptr" "rune" "size" "f32" "f64" "String" "Unit"))
(defconst vitte-literals '("true" "false" "null"))

(defvar vitte-font-lock-keywords
  `((,(regexp-opt vitte-keywords 'symbols) . font-lock-keyword-face)
    (,(regexp-opt vitte-types 'symbols) . font-lock-type-face)
    (,(regexp-opt vitte-literals 'symbols) . font-lock-constant-face)
    ("^\\s-*#import\\s-*<[^>]*>" . font-lock-preprocessor-face)
    ("\\_<\\(proc\\|extern[ \t]+proc\\)\\_>[ \t]+\\([A-Za-z_][A-Za-z0-9_]*\\)" 2 font-lock-function-name-face)
    ("\\_<struct\\_>[ \t]+\\([A-Za-z_][A-Za-z0-9_]*\\)" 1 font-lock-type-face)
    ("\\_<\\(mut\\|const\\)\\_>[ \t]+\\([A-Za-z_][A-Za-z0-9_]*\\)" 2 font-lock-variable-name-face)
    ("\\_<for\\_>[ \t]+\\([A-Za-z_][A-Za-z0-9_]*\\)\\_>[ \t]+in\\_>" 1 font-lock-variable-name-face)
    ("[(,][ \t]*\\([A-Za-z_][A-Za-z0-9_]*\\)[ \t]*:" 1 font-lock-variable-name-face)
    ("\\_<\\([A-Za-z_][A-Za-z0-9_]*\\)\\_>[ \t]*(" 1 font-lock-function-name-face)
    ("\\\\\\([\\\\\"nrt0]\\)" . font-lock-constant-face)
    ("\\_<\\(TODO\\|FIXME\\|BUG\\|HACK\\|NOTE\\|XXX\\)\\_>" . font-lock-warning-face)))

(defvar vitte-imenu-generic-expression
  '(("Procedures" "^\\s-*\\(?:extern\\s-+\\)?proc\\s-+\\([A-Za-z0-9_]+\\)" 1)
    ("Structures" "^\\s-*struct\\s-+\\([A-Za-z0-9_]+\\)" 1)))

(defun vitte--syntax-propertize-import (start end)
  "Keep the # in #import directives out of line-comment syntax."
  (save-excursion
    (goto-char start)
    (while (re-search-forward "^[ \t]*#import\\_>" end t)
      (let ((hash (save-excursion (goto-char (match-beginning 0)) (search-forward "#" (line-end-position) t))))
        (when hash (put-text-property (1- hash) hash 'syntax-table (string-to-syntax ".")))))))

(defun vitte--completion-at-point ()
  (let ((bounds (bounds-of-thing-at-point 'symbol)))
    (when bounds
      (list (car bounds) (cdr bounds)
            (append vitte-keywords vitte-types vitte-literals)
            :exclusive 'no))))

(defun vitte--file-or-error ()
  (or (buffer-file-name) (user-error "Buffer is not visiting a file")))

(defun vitte--run (subcommand file)
  (save-buffer)
  (compile (mapconcat #'shell-quote-argument
                      (list vitte-binary subcommand file) " ")))

(defun vitte-check-buffer () (interactive) (vitte--run "check" (vitte--file-or-error)))
(defun vitte-build-buffer () (interactive) (vitte--run "build" (vitte--file-or-error)))
(defun vitte-run-buffer () (interactive) (vitte--run "run" (vitte--file-or-error)))
(defun vitte-emit-ir-buffer () (interactive) (vitte--run "emit-ir" (vitte--file-or-error)))

(defun vitte-format-buffer ()
  "Expand tabs in leading indentation using the bundled helper."
  (interactive)
  (let ((output (generate-new-buffer " *vitte-format*")))
    (unwind-protect
        (let ((status (call-process-region (point-min) (point-max) vitte-editor-binary nil output nil "format" "-")))
          (unless (and (integerp status) (zerop status))
            (user-error "Vitte formatter failed: %s" (with-current-buffer output (buffer-string))))
          (let ((text (with-current-buffer output (buffer-string))) (position (point)))
            (unless (equal text (buffer-string))
              (atomic-change-group (erase-buffer) (insert text)))
            (goto-char (min position (point-max)))))
      (kill-buffer output))))

(defun vitte-start-lsp ()
  (interactive)
  (require 'eglot)
  (add-to-list 'eglot-server-programs
               `(vitte-mode . (,vitte-editor-binary "--compiler" ,vitte-binary "lsp" "--stdio")))
  (eglot-ensure))

(defvar vitte-mode-map
  (let ((map (make-sparse-keymap)))
    (define-key map (kbd "RET") #'vitte-newline-and-indent)
    (define-key map (kbd "C-c C-c") #'vitte-check-buffer)
    (define-key map (kbd "C-c C-b") #'vitte-build-buffer)
    (define-key map (kbd "C-c C-r") #'vitte-run-buffer)
    (define-key map (kbd "C-c C-i") #'vitte-emit-ir-buffer)
    (define-key map (kbd "C-c C-f") #'vitte-format-buffer)
    (define-key map (kbd "C-c C-l") #'vitte-start-lsp)
    map))

(defvar vitte-mode-syntax-table
  (let ((table (make-syntax-table)))
    (modify-syntax-entry ?_ "w" table)
    (modify-syntax-entry ?# "<" table)
    (modify-syntax-entry ?\n ">" table)
    (modify-syntax-entry ?\" "\"" table)
    table))

;;;###autoload
(define-derived-mode vitte-mode prog-mode "Vitte"
  "Major mode for the implemented Vitte grammar."
  :keymap vitte-mode-map
  :syntax-table vitte-mode-syntax-table
  (setq-local indent-tabs-mode nil)
  (setq-local tab-width 4)
  (setq-local font-lock-defaults '(vitte-font-lock-keywords))
  (setq-local syntax-propertize-function #'vitte--syntax-propertize-import)
  (setq-local comment-start "# ")
  (setq-local comment-end "")
  (setq-local comment-start-skip "#+[ \t]*")
  (setq-local imenu-generic-expression vitte-imenu-generic-expression)
  (add-hook 'completion-at-point-functions #'vitte--completion-at-point nil t)
  (require 'vitte-indent nil t)
  (setq-local indent-line-function #'vitte-indent-line))

;;;###autoload
(add-to-list 'auto-mode-alist '("\\.\\(vit\\|vitl\\)\\'" . vitte-mode))

(provide 'vitte-mode)
;;; vitte-mode.el ends here
