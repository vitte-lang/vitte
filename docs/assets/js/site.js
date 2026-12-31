// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

(() => {
  "use strict";

  const root = document.documentElement;
  const themeButton = document.querySelector("[data-theme-toggle]");
  const themeKey = "vitte-site-theme";
  try {
    const saved = localStorage.getItem(themeKey);
    root.dataset.theme = saved === "light" || saved === "dark"
      ? saved
      : (matchMedia("(prefers-color-scheme: light)").matches ? "light" : "dark");
  } catch (_) {
    root.dataset.theme = "dark";
  }
  const syncThemeLabel = () => {
    if (!themeButton) return;
    const light = root.dataset.theme === "light";
    themeButton.textContent = light ? "Dark mode" : "Light mode";
    themeButton.setAttribute("aria-label", `Switch to ${light ? "dark" : "light"} mode`);
  };
  syncThemeLabel();
  themeButton?.addEventListener("click", () => {
    root.dataset.theme = root.dataset.theme === "light" ? "dark" : "light";
    try { localStorage.setItem(themeKey, root.dataset.theme); } catch (_) { /* Private browsing can deny storage. */ }
    syncThemeLabel();
  });

  const activeKeywords = new Set([
    "proc", "extern", "struct", "const", "mut", "return", "if", "elif", "else",
    "while", "for", "in", "break", "continue", "and", "or", "not", "true", "false",
    "null", "printn", "println"
  ]);
  const primitiveTypes = new Set([
    "Bool", "i8", "i16", "i32", "i64", "int", "u8", "u16", "u32", "u64", "uint",
    "uintptr", "rune", "size", "f32", "f64", "String", "Unit"
  ]);
  const tokenPattern = /#import\b[\t ]*<[^>\r\n]+>|#[^\r\n]*|"(?:\\["\\nrt0]|[^"\\\r\n])*"|(?:\d+\.\d+(?:[eE][+-]?\d+)?|\d+[eE][+-]?\d+|0[xX][\da-fA-F]+|0[bB][01]+|0[oO][0-7]+|\d+)|[A-Za-z_][A-Za-z_0-9]*|==|!=|<=|>=|\+=|-=|\*=|\/=|%=|->|\.\.|[+*\/%=&<>!?-]/g;
  document.querySelectorAll("pre code.language-vit, pre code.language-vitte, pre code.language-vitl").forEach((code) => {
    const source = code.textContent || "";
    let output = "";
    let cursor = 0;
    let previous = "";
    for (const match of source.matchAll(tokenPattern)) {
      const token = match[0];
      const start = match.index ?? 0;
      output += escapeHtml(source.slice(cursor, start));
      let className = "";
      if (token.startsWith("#import")) className = "syntax-directive";
      else if (token.startsWith("#")) className = "syntax-comment";
      else if (token.startsWith('"')) className = "syntax-string";
      else if (/^(\d|0[xX]|0[bB]|0[oO])/.test(token)) className = "syntax-number";
      else if (activeKeywords.has(token)) className = "syntax-keyword";
      else if (primitiveTypes.has(token)) className = "syntax-type";
      else if (/^(==|!=|<=|>=|\+=|-=|\*=|\/=|%=|->|\.\.|[+*\/%=&<>!?-])$/.test(token)) className = "syntax-operator";
      else if (previous === "proc") className = "syntax-function";
      output += className ? `<span class="${className}">${escapeHtml(token)}</span>` : escapeHtml(token);
      cursor = start + token.length;
      if (!token.startsWith("#")) previous = token;
    }
    output += escapeHtml(source.slice(cursor));
    code.innerHTML = output;
  });

  document.querySelectorAll("pre code").forEach((code, index) => {
    const pre = code.parentElement;
    if (!pre || pre.querySelector(".copy-code")) return;
    const button = document.createElement("button");
    button.className = "copy-code";
    button.type = "button";
    button.textContent = "Copy";
    button.setAttribute("aria-label", `Copy code example ${index + 1}`);
    button.addEventListener("click", async () => {
      try {
        await navigator.clipboard.writeText(code.textContent || "");
        button.textContent = "Copied";
      } catch (_) {
        const range = document.createRange();
        range.selectNodeContents(code);
        const selection = getSelection();
        selection?.removeAllRanges();
        selection?.addRange(range);
        button.textContent = "Select and copy";
      }
      setTimeout(() => { button.textContent = "Copy"; }, 1800);
    });
    pre.append(button);
  });

  const toc = document.querySelector("#page-toc");
  if (toc) {
    const headings = [...document.querySelectorAll(".main-content h2, .main-content h3")];
    if (!headings.some((heading) => heading.tagName === "H2")) {
      toc.parentElement?.setAttribute("hidden", "");
    } else {
      headings.forEach((heading) => {
        if (!heading.id) heading.id = slug(heading.textContent || "section");
        const link = document.createElement("a");
        link.className = heading.tagName === "H3" ? "toc-h3" : "toc-h2";
        link.href = `#${encodeURIComponent(heading.id)}`;
        link.textContent = heading.textContent?.replace(/\s+#$/, "") || "Section";
        toc.append(link);
      });
    }
  }

  const dialog = document.querySelector("[data-search-dialog]");
  const openButton = document.querySelector("[data-search-open]");
  const input = document.querySelector("#site-search");
  const resultList = document.querySelector("[data-search-results]");
  const status = document.querySelector("[data-search-status]");
  const packageFilter = document.querySelector("#site-package-filter");
  const kindFilter = document.querySelector("#site-kind-filter");
  let searchIndex;
  let searchPromise;
  const openSearch = () => {
    if (!dialog) return;
    if (typeof dialog.showModal === "function") dialog.showModal();
    else dialog.hidden = false;
    input?.focus();
  };
  openButton?.addEventListener("click", openSearch);
  document.addEventListener("keydown", (event) => {
    if ((event.key === "k" && (event.metaKey || event.ctrlKey)) ||
        (event.key === "/" && !["INPUT", "TEXTAREA", "SELECT"].includes(document.activeElement?.tagName))) {
      event.preventDefault();
      openSearch();
    }
  });
  dialog?.addEventListener("click", (event) => {
    if (event.target === dialog) dialog.close?.();
  });
  async function loadIndex() {
    if (!searchPromise) {
      searchPromise = fetch("/search-index.json", { credentials: "same-origin" }).then((response) => {
        if (!response.ok) throw new Error("Search data is unavailable");
        return response.json();
      }).then((data) => {
        const symbols = (data.symbols || []).map((entry) => {
          if (Array.isArray(entry)) {
            const [name, kind, module, packageName] = entry;
            return { name, kind, module, package: packageName, url: `/packages/${packageName}/documentation.txt` };
          }
          return entry;
        });
        searchIndex = [...(data.pages || []), ...symbols];
        return searchIndex;
      });
    }
    return searchPromise;
  }
  async function updateSearchResults() {
    if (!input || !resultList || !status) return;
    const query = input.value.trim().toLocaleLowerCase();
    const packageName = packageFilter ? packageFilter.value : "all";
    const declarationKind = kindFilter ? kindFilter.value : "all";
    const filtering = packageName !== "all" || declarationKind !== "all";
    resultList.replaceChildren();
    if (query.length < 2 && !filtering) { status.textContent = "Type at least two characters or choose an API filter."; return; }
    status.textContent = "Searching pages and package symbols…";
    try {
      const records = await loadIndex();
      const terms = query.split(/\s+/).filter(Boolean);
      const ranked = [];
      for (const record of records) {
        if (packageName !== "all" && record.package !== packageName) continue;
        if (declarationKind !== "all" && record.category !== declarationKind) continue;
        const name = (record.name || "").toLocaleLowerCase();
        const haystack = `${name} ${record.package || ""} ${record.module || ""} ${record.description || ""} ${record.kind || ""} ${record.category || ""} ${record.signature || ""} ${record.source || ""}`.toLocaleLowerCase();
        if (!terms.every((term) => haystack.includes(term))) continue;
        let score = name === query ? 0 : name.startsWith(query) ? 1 : name.includes(query) ? 2 : 3;
        if (record.kind === "page") score += 1;
        ranked.push([score, record]);
      }
      ranked.sort((a, b) => a[0] - b[0] || a[1].name.localeCompare(b[1].name));
      const hits = ranked.slice(0, 24);
      status.textContent = `${ranked.length} result${ranked.length === 1 ? "" : "s"}${ranked.length > hits.length ? ` · showing ${hits.length}` : ""}.`;
      for (const [, record] of hits) {
        const item = document.createElement("li");
        const link = document.createElement("a");
        link.href = record.url || "/";
        link.textContent = record.name || "Untitled";
        if (record.signature) link.title = record.signature;
        if (record.kind !== "page") {
          const meta = document.createElement("small");
          meta.textContent = `${record.package} / ${record.module} · ${record.kind} · ${record.signature || "full reference"}`;
          link.append(meta);
        } else if (record.description) {
          const meta = document.createElement("small");
          meta.textContent = record.description;
          link.append(meta);
        }
        item.append(link);
        if (record.sourceUrl) {
          const sourceLink = document.createElement("a");
          sourceLink.className = "search-source-link";
          sourceLink.href = record.sourceUrl;
          sourceLink.textContent = "Source";
          item.append(sourceLink);
        }
        resultList.append(item);
      }
      if (!hits.length) status.textContent = "No matching pages or package symbols.";
    } catch (error) {
      status.textContent = error.message || "Search could not be loaded.";
    }
  }
  input?.addEventListener("input", updateSearchResults);
  packageFilter?.addEventListener("change", updateSearchResults);
  kindFilter?.addEventListener("change", updateSearchResults);

  function escapeHtml(value) {
    return value.replace(/[&<>"']/g, (character) => ({
      "&": "&amp;", "<": "&lt;", ">": "&gt;", "\"": "&quot;", "'": "&#39;"
    })[character]);
  }
  function slug(value) {
    return value.trim().toLowerCase().replace(/[^a-z0-9\s-]/g, "").replace(/\s+/g, "-");
  }
})();
