(() => {
  "use strict";
  const storageKey = "vitte-course-progress-v1";
<<<<<<< Updated upstream
  function parseState(serialized) {
    if (!serialized) return { ok: true, value: Object.create(null) };
    try {
      const saved = JSON.parse(serialized);
      if (!saved || typeof saved !== "object" || Array.isArray(saved)) {
        return { ok: true, value: Object.create(null) };
      }
      const value = Object.create(null);
      for (const [course, lessons] of Object.entries(saved)) {
        if (Array.isArray(lessons)) {
          value[course] = [...new Set(lessons.filter((lesson) => typeof lesson === "string"))];
        }
      }
      return { ok: true, value };
    } catch (_) {
      return { ok: true, value: Object.create(null) };
    }
  }

  function readState() {
    try {
      return parseState(localStorage.getItem(storageKey));
    } catch (_) {
      return { ok: false, value: Object.create(null) };
    }
  }

  let state = readState().value;

  function completed(course, source = state) {
    return new Set(Array.isArray(source[course]) ? source[course] : []);
  }

  function save(nextState) {
    try {
      localStorage.setItem(storageKey, JSON.stringify(nextState));
      return true;
    } catch (_) {
      return false;
    }
  }

  function showStorageStatus(button, message) {
    let status = document.querySelector("[data-course-storage-status]");
    if (!status) {
      status = document.createElement("p");
      status.dataset.courseStorageStatus = "";
      status.setAttribute("role", "status");
      status.setAttribute("aria-live", "polite");
      button.insertAdjacentElement("afterend", status);
    }
    status.textContent = message;
=======
  let state = {};
  try {
    const saved = JSON.parse(localStorage.getItem(storageKey) || "{}");
    if (saved && typeof saved === "object" && !Array.isArray(saved)) state = saved;
  } catch (_) {
    state = {};
  }

  function completed(course) {
    const values = state[course];
    return Array.isArray(values) ? new Set(values) : new Set();
  }

  function save() {
    try { localStorage.setItem(storageKey, JSON.stringify(state)); } catch (_) { /* Progress remains usable for this page when storage is disabled. */ }
>>>>>>> Stashed changes
  }

  function updateProgress() {
    document.querySelectorAll("[data-course-progress]").forEach((panel) => {
<<<<<<< Updated upstream
      const count = completed(panel.dataset.course || "").size;
=======
      const course = panel.dataset.course || "";
      const count = completed(course).size;
>>>>>>> Stashed changes
      const total = Number(panel.dataset.total || 0);
      const bar = panel.querySelector("[data-progress-bar]");
      const label = panel.querySelector("[data-progress-count]");
      if (bar) bar.value = Math.min(count, total);
      if (label) label.textContent = `${Math.min(count, total)} of ${total} complete`;
    });
    document.querySelectorAll("[data-course-summary]").forEach((card) => {
<<<<<<< Updated upstream
      const count = completed(card.dataset.course || "").size;
=======
      const course = card.dataset.course || "";
      const count = completed(course).size;
>>>>>>> Stashed changes
      const total = Number(card.dataset.total || 0);
      const bar = card.querySelector("progress");
      const label = card.querySelector("[data-progress-count]");
      if (bar) bar.value = Math.min(count, total);
      if (label) label.textContent = `${Math.min(count, total)} / ${total} lessons completed`;
    });
<<<<<<< Updated upstream
    const course = document.querySelector("[data-course]")?.dataset.course || "";
    document.querySelectorAll("[data-mark-complete]").forEach((button) => {
      const done = completed(course).has(button.dataset.lesson || "");
=======
    document.querySelectorAll("[data-mark-complete]").forEach((button) => {
      const done = completed(document.querySelector("[data-course]")?.dataset.course || "").has(button.dataset.lesson || "");
>>>>>>> Stashed changes
      button.setAttribute("aria-pressed", String(done));
      button.textContent = done ? "Completed · click to undo" : "Mark this lesson complete";
    });
  }

  document.querySelectorAll("[data-mark-complete]").forEach((button) => {
    button.addEventListener("click", () => {
      const course = document.querySelector("[data-course]")?.dataset.course || "";
      const lesson = button.dataset.lesson || "";
<<<<<<< Updated upstream
      const latest = readState();
      if (!latest.ok) {
        showStorageStatus(button, "Progress could not be saved because browser storage is unavailable.");
        return;
      }
      const nextState = latest.value;
      const values = completed(course, nextState);
      if (values.has(lesson)) values.delete(lesson); else values.add(lesson);
      nextState[course] = [...values];
      if (!save(nextState)) {
        state = latest.value;
        updateProgress();
        showStorageStatus(button, "Progress could not be saved. Check your browser storage settings and try again.");
        return;
      }
      state = nextState;
      const status = document.querySelector("[data-course-storage-status]");
      if (status) status.textContent = "";
=======
      const values = completed(course);
      if (values.has(lesson)) values.delete(lesson); else values.add(lesson);
      state[course] = [...values];
      save();
>>>>>>> Stashed changes
      updateProgress();
    });
  });

<<<<<<< Updated upstream
  window.addEventListener("storage", (event) => {
    if (event.key !== storageKey) return;
    state = parseState(event.newValue).value;
    updateProgress();
  });

=======
>>>>>>> Stashed changes
  document.querySelectorAll("form[data-quiz]").forEach((form) => {
    form.addEventListener("submit", (event) => {
      event.preventDefault();
      const selected = form.querySelector('input[type="radio"]:checked');
      const feedback = form.querySelector("[data-quiz-feedback]");
      if (!feedback) return;
      if (!selected) {
        feedback.textContent = "Choose an answer before checking.";
        feedback.dataset.state = "incomplete";
        return;
      }
      const correct = selected.value === form.dataset.correct;
      feedback.textContent = `${correct ? "Correct." : "Review this answer."} ${selected.dataset.feedback || ""}`;
      feedback.dataset.state = correct ? "correct" : "incorrect";
    });
  });

<<<<<<< Updated upstream
  const learningKey = "vitte-learning-tools-v1";
  const validCourseUrl = (value) => typeof value === "string" && /^\/cours\/[A-Za-z0-9/_-]+\/?$/.test(value);

  function readLearningState() {
    try {
      const saved = JSON.parse(localStorage.getItem(learningKey) || "{}");
      const history = Array.isArray(saved.history)
        ? saved.history.filter((item) => item && validCourseUrl(item.url) && typeof item.title === "string").slice(0, 20)
        : [];
      const favorites = Array.isArray(saved.favorites)
        ? [...new Set(saved.favorites.filter(validCourseUrl))]
        : [];
      return { history, favorites };
    } catch (_) {
      return { history: [], favorites: [] };
    }
  }

  function saveLearningState(next) {
    try {
      localStorage.setItem(learningKey, JSON.stringify(next));
      return true;
    } catch (_) {
      return false;
    }
  }

  function renderLearningLists(saved) {
    const historyList = document.querySelector("[data-learning-history]");
    const favoritesList = document.querySelector("[data-learning-favorites]");
    const historyEmpty = document.querySelector("[data-history-empty]");
    const favoritesEmpty = document.querySelector("[data-favorites-empty]");
    const makeEntry = (item) => {
      const row = document.createElement("li");
      const link = document.createElement("a");
      link.href = item.url;
      link.textContent = item.title || item.url;
      row.append(link);
      return row;
    };
    if (historyList) {
      historyList.replaceChildren(...saved.history.map(makeEntry));
      if (historyEmpty) historyEmpty.hidden = saved.history.length > 0;
    }
    if (favoritesList) {
      const favoriteItems = saved.favorites.map((url) =>
        saved.history.find((item) => item.url === url) || { url, title: url }
      );
      favoritesList.replaceChildren(...favoriteItems.map(makeEntry));
      if (favoritesEmpty) favoritesEmpty.hidden = favoriteItems.length > 0;
    }
  }

  let learningState = readLearningState();
  const currentLesson = document.querySelector(".lesson[data-lesson]");
  if (currentLesson && validCourseUrl(currentLesson.dataset.lesson)) {
    const heading = currentLesson.querySelector(".lesson-header h1");
    const visit = {
      url: currentLesson.dataset.lesson,
      title: heading ? heading.textContent.trim() : document.title,
      course: currentLesson.dataset.course || ""
    };
    learningState.history = [visit, ...learningState.history.filter((item) => item.url !== visit.url)].slice(0, 20);
    saveLearningState(learningState);
  }

  const favoriteButton = document.querySelector("[data-toggle-favorite]");
  const favoriteStatus = document.querySelector("[data-favorite-status]");
  function updateFavoriteButton() {
    if (!favoriteButton) return;
    const selected = learningState.favorites.includes(favoriteButton.dataset.lesson || "");
    favoriteButton.setAttribute("aria-pressed", String(selected));
    favoriteButton.textContent = selected ? "Remove this lesson from favorites" : "Save this lesson to favorites";
  }

  if (favoriteButton) {
    favoriteButton.addEventListener("click", () => {
      const url = favoriteButton.dataset.lesson || "";
      if (!validCourseUrl(url)) return;
      const exists = learningState.favorites.includes(url);
      learningState.favorites = exists
        ? learningState.favorites.filter((item) => item !== url)
        : [...learningState.favorites, url];
      const saved = saveLearningState(learningState);
      updateFavoriteButton();
      renderLearningLists(learningState);
      if (favoriteStatus) favoriteStatus.textContent = saved ? "Favorites saved in this browser." : "Favorites could not be saved because browser storage is unavailable.";
    });
  }
  updateFavoriteButton();
  renderLearningLists(learningState);

  const difficultyFilter = document.querySelector('[data-course-filter="difficulty"]');
  const packageFilter = document.querySelector('[data-course-filter="package"]');
  const filterStatus = document.querySelector("[data-course-filter-status]");
  const courseCards = Array.from(document.querySelectorAll("[data-course-summary]"));
  function updateCourseFilters() {
    if (!courseCards.length) return;
    const difficulty = difficultyFilter ? difficultyFilter.value : "all";
    const packageName = packageFilter ? packageFilter.value : "all";
    let visible = 0;
    const visibleCourses = new Set();
    courseCards.forEach((card) => {
      const matches = (difficulty === "all" || card.dataset.difficulty === difficulty)
        && (packageName === "all" || card.dataset.package === packageName);
      card.hidden = !matches;
      if (matches) {
        visible += 1;
        visibleCourses.add(card.dataset.course || "");
      }
    });
    document.querySelectorAll("[data-course-section]").forEach((section) => {
      section.hidden = !visibleCourses.has(section.dataset.courseSection || "");
    });
    if (filterStatus) filterStatus.textContent = `Showing ${visible} of ${courseCards.length} learning paths.`;
  }
  if (difficultyFilter) difficultyFilter.addEventListener("change", updateCourseFilters);
  if (packageFilter) packageFilter.addEventListener("change", updateCourseFilters);
  updateCourseFilters();

  window.addEventListener("storage", (event) => {
    if (event.key !== learningKey) return;
    learningState = readLearningState();
    updateFavoriteButton();
    renderLearningLists(learningState);
  });

=======
>>>>>>> Stashed changes
  updateProgress();
})();
