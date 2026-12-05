(() => {
    const root = document.documentElement;
    const button = document.getElementById("theme-toggle");
    if (!button) return;

    let theme = "light";
    try {
        theme = localStorage.getItem("lois-theme") || "light";
    } catch (_) {}

    function applyTheme(value) {
        const dark = value === "dark";
        root.dataset.theme = dark ? "dark" : "light";
        button.textContent = dark ? "Light mode" : "Dark mode";
        button.setAttribute("aria-label", dark ? "Switch to light mode" : "Switch to dark mode");
        button.setAttribute("aria-pressed", String(dark));
    }

    applyTheme(theme);

    button.addEventListener("click", () => {
        theme = root.dataset.theme === "dark" ? "light" : "dark";
        applyTheme(theme);
        try {
            localStorage.setItem("lois-theme", theme);
        } catch (_) {}
    });
})();
