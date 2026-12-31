; SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
; VITTEFOUNDATION PUBLIC LICENSE
; Version 1.0 — 2026
; Copyright (C) 2026 VitteFoundation
; https://vitte-lang.org/

;;; vitte-indent.el --- Indentation helpers for Vitte -*- lexical-binding: t; -*-

(defgroup vitte-indent nil "Four-space indentation for Vitte." :group 'languages)
(defcustom vitte-indent-offset 4 "Indent width used by Vitte." :type 'integer :group 'vitte-indent)

(defun vitte--blank-line-p ()
  (save-excursion
    (beginning-of-line)
    (looking-at-p "[ \t]*$")))

(defun vitte--previous-code-line ()
  (save-excursion
    (if (= (line-number-at-pos) 1)
        ""
      (forward-line -1)
      (while (and (> (point) (point-min)) (vitte--blank-line-p))
        (forward-line -1))
      (buffer-substring-no-properties (line-beginning-position) (line-end-position)))))

(defun vitte--block-header-p (line)
  (string-match-p
   "^[ \t]*\\(?:extern[ \t]+\\)?\\(?:proc\\|struct\\|if\\|elif\\|else\\|while\\|for\\)\\_>"
   line))

(defun vitte--compute-indent ()
  "Indent from the previous logical line and Vitte compound headers."
  (save-excursion
    (back-to-indentation)
    (let* ((current (buffer-substring-no-properties (point) (line-end-position)))
           (previous (vitte--previous-code-line))
           (base (save-excursion
                   (if (= (line-number-at-pos) 1)
                       0
                     (forward-line -1)
                     (while (and (> (point) (point-min)) (vitte--blank-line-p))
                       (forward-line -1))
                     (current-indentation)))))
      (cond
       ((string-match-p "^\\(?:elif\\|else\\)\\_>" current)
        (max 0 (- base vitte-indent-offset)))
       ((vitte--block-header-p previous)
        (+ base vitte-indent-offset))
       (t base)))))

(defun vitte-indent-line ()
  "Indent the current line according to significant indentation."
  (interactive)
  (let ((offset (- (point-max) (point)))
        (indent (vitte--compute-indent)))
    (beginning-of-line)
    (delete-horizontal-space)
    (indent-to indent)
    (when (> (- (point-max) offset) (point))
      (goto-char (- (point-max) offset)))))

(defun vitte-indent-region (begin end)
  (interactive "r")
  (let ((limit (copy-marker end)))
    (unwind-protect
        (save-excursion
          (goto-char begin)
          (while (< (point) limit)
            (unless (vitte--blank-line-p)
              (vitte-indent-line))
            (forward-line 1)))
      (set-marker limit nil))))

(defun vitte-newline-and-indent ()
  (interactive)
  (newline)
  (vitte-indent-line))

(provide 'vitte-indent)
;;; vitte-indent.el ends here
