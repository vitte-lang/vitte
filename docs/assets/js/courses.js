(() => {
  "use strict";
  const storageKey = "vitte-course-progress-v1";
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
  }

  function updateProgress() {
    document.querySelectorAll("[data-course-progress]").forEach((panel) => {
      const count = completed(panel.dataset.course || "").size;
      const total = Number(panel.dataset.total || 0);
      const bar = panel.querySelector("[data-progress-bar]");
      const label = panel.querySelector("[data-progress-count]");
      if (bar) bar.value = Math.min(count, total);
      if (label) label.textContent = `${Math.min(count, total)} of ${total} complete`;
    });
    document.querySelectorAll("[data-course-summary]").forEach((card) => {
      const count = completed(card.dataset.course || "").size;
      const total = Number(card.dataset.total || 0);
      const bar = card.querySelector("progress");
      const label = card.querySelector("[data-progress-count]");
      if (bar) bar.value = Math.min(count, total);
      if (label) label.textContent = `${Math.min(count, total)} / ${total} lessons completed`;
    });
    const course = document.querySelector("[data-course]")?.dataset.course || "";
    document.querySelectorAll("[data-mark-complete]").forEach((button) => {
      const done = completed(course).has(button.dataset.lesson || "");
      button.setAttribute("aria-pressed", String(done));
      button.textContent = done ? "Completed · click to undo" : "Mark this lesson complete";
    });
  }

  document.querySelectorAll("[data-mark-complete]").forEach((button) => {
    button.addEventListener("click", () => {
      const course = document.querySelector("[data-course]")?.dataset.course || "";
      const lesson = button.dataset.lesson || "";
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
      updateProgress();
    });
  });

  window.addEventListener("storage", (event) => {
    if (event.key !== storageKey) return;
    state = parseState(event.newValue).value;
    updateProgress();
  });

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

  updateProgress();
})();
