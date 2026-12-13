(function () {
    const btn = document.getElementById("logout-btn");
    if (!btn) return;
    btn.addEventListener("click", async function () {
        btn.disabled = true;
        try {
            await fetch("/api/auth/logout", {
                method: "POST",
                headers: { "X-CSRF-Token": btn.dataset.csrf || "" }
            });
        } finally {
            window.location.href = "/login";
        }
    });
})();
