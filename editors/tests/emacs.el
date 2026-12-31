; SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
; VITTEFOUNDATION PUBLIC LICENSE
; Version 1.0 — 2026
; Copyright (C) 2026 VitteFoundation
; https://vitte-lang.org/

;;; -*- lexical-binding: t; -*-
(require 'ert)
(require 'vitte-mode)
(require 'vitte-indent)

(ert-deftest vitte-indent-significant-blocks ()
  (with-temp-buffer
    (insert "proc main()\nif true\nmut value = 2\nelse\nprintln(\"ok\")\n")
    (vitte-mode)
    (indent-region (point-min) (point-max))
    (goto-char (point-min))
    (let (actual)
      (while (not (eobp))
        (push (current-indentation) actual)
        (forward-line 1))
      (should (equal (nreverse actual) '(0 4 8 4 8))))))

(ert-deftest vitte-hash-comments-and-import-directive ()
  (with-temp-buffer
    (vitte-mode)
    (insert "# comment\n#import <io>\nmut value = 1\n")
    (goto-char (point-min))
    (search-forward "comment")
    (should (nth 4 (syntax-ppss)))
    (search-forward "io")
    (should-not (nth 4 (syntax-ppss)))
    (search-forward "value")
    (should-not (nth 4 (syntax-ppss)))))

(ert-deftest vitte-build-uses-supported-command ()
  (cl-letf (((symbol-function 'vitte--file-or-error) (lambda () "/tmp/a b.vit"))
            ((symbol-function 'vitte--run)
             (lambda (command file)
               (should (equal command "build"))
               (should (equal file "/tmp/a b.vit")))))
    (vitte-build-buffer)))

(ert-run-tests-batch-and-exit)
