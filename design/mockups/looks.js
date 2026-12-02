// The look switch for the *-light.html mockups: sets data-look on <html>
// (light, dark, light-glass, dark-glass), from the buttons or the page's
// #hash (e.g. Main-light.html#dark-glass). Light when nothing is chosen.
(function () {
  const looks = ["dark", "light", "light-glass", "dark-glass"];
  function apply(look) {
    if (!looks.includes(look)) look = "light";
    document.documentElement.dataset.look = look;
    document.querySelectorAll(".looks button[data-set]").forEach(b =>
      b.setAttribute("aria-pressed", String(b.dataset.set === look)));
  }
  document.addEventListener("click", e => {
    const b = e.target.closest(".looks button[data-set]");
    if (!b) return;
    history.replaceState(null, "", "#" + b.dataset.set);
    apply(b.dataset.set);
  });
  window.addEventListener("hashchange", () => apply(location.hash.slice(1)));
  apply(location.hash.slice(1));
  document.addEventListener("DOMContentLoaded", () => apply(location.hash.slice(1)));
})();
