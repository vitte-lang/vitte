// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

(function () {
  const cards = Array.from(document.querySelectorAll('[data-package-card]'));
  if (!cards.length) return;

  const fields = {
    query: document.getElementById('package-search'),
    category: document.getElementById('package-category-filter'),
    author: document.getElementById('package-author-filter'),
    version: document.getElementById('package-version-filter'),
    license: document.getElementById('package-license-filter'),
    platform: document.getElementById('package-platform-filter'),
    compatibility: document.getElementById('package-compatibility-filter'),
  };
  const status = document.getElementById('package-filter-status');
  const empty = document.getElementById('package-no-results');
  const reset = document.getElementById('package-filter-reset');

  function normalize(value) {
    return String(value || '').normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLocaleLowerCase().trim();
  }

  function update() {
    const filters = {
      query: normalize(fields.query && fields.query.value),
      category: normalize(fields.category && fields.category.value),
      author: normalize(fields.author && fields.author.value),
      version: normalize(fields.version && fields.version.value),
      license: normalize(fields.license && fields.license.value),
      platform: normalize(fields.platform && fields.platform.value),
      compatibility: normalize(fields.compatibility && fields.compatibility.value),
    };
    let visible = 0;
    cards.forEach((card) => {
      const categories = normalize(card.dataset.category).split(/\s+/).filter(Boolean);
      const matches = (!filters.query || normalize(card.dataset.search).includes(filters.query))
        && (!filters.category || categories.includes(filters.category))
        && (!filters.author || normalize(card.dataset.author).includes(filters.author))
        && (!filters.version || normalize(card.dataset.version).includes(filters.version))
        && (!filters.license || normalize(card.dataset.license).includes(filters.license))
        && (!filters.platform || normalize(card.dataset.platform).includes(filters.platform))
        && (!filters.compatibility || normalize(card.dataset.compatibility).includes(filters.compatibility));
      card.hidden = !matches;
      if (matches) visible += 1;
    });
    if (status) status.textContent = `${visible} résultat${visible === 1 ? '' : 's'} sur ${cards.length}`;
    if (empty) empty.hidden = visible !== 0;
  }

  Object.values(fields).forEach((field) => {
    if (field) field.addEventListener(field.tagName === 'SELECT' ? 'change' : 'input', update);
  });
  if (reset) {
    reset.addEventListener('click', () => {
      Object.values(fields).forEach((field) => { if (field) field.value = ''; });
      update();
      if (fields.query) fields.query.focus();
    });
  }
  update();
}());
