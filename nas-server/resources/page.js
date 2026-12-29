// Quillbinder Server's pages: ask every two seconds for the part of the page that changes. Without scripts the page works too; it
// is then loaded again by hand.
"use strict";
(function () {
  function watch(box) {
  let last = null;

  // what the reader has open or chosen stays so
  function put(text) {
    const open = Array.from(box.querySelectorAll("details[open]"), d => d.id);
    const chosen = Array.from(box.querySelectorAll("select"), s => [s.id, s.value]);
    // (only what the reader has changed: a device that tells its key later comes with the tick that the locks give it)
    const ticked = Array.from(box.querySelectorAll("input[type=checkbox]")).filter(c => c.checked !== c.defaultChecked).map(c => [c.id, c.checked]);
    const at = document.activeElement && box.contains(document.activeElement) ? document.activeElement.id : "";
    box.innerHTML = text;
    for (const id of open) {
      const d = document.getElementById(id);
      if (d) d.open = true;
    }
    for (const [id, value] of chosen) {
      const s = document.getElementById(id);
      if (s && Array.from(s.options).some(o => o.value === value)) s.value = value;
    }
    for (const [id, on] of ticked) {
      const c = document.getElementById(id);
      if (c && !c.disabled) c.checked = on;
    }
    const again = at && document.getElementById(at);
    if (again) again.focus();
  }

  async function look() {
    try {
      const answer = await fetch(box.dataset.from || "/live", { credentials: "same-origin", cache: "no-store" });
      if (answer.status === 403) {
        location.reload(); // logged out: the page shows the login
        return;
      }
      if (answer.ok) {
        const text = await answer.text();
        if (text !== last) put(text);
        last = text;
        document.body.classList.remove("away");
      }
    } catch (e) {
      document.body.classList.add("away");
    }
    setTimeout(look, 2000);
  }
  look();
  }
  for (const box of document.querySelectorAll("#live, .live")) watch(box);
})();
