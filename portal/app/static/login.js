document.getElementById("login-form").addEventListener("submit", async function (e) {
    e.preventDefault();
    const err = document.getElementById("auth-error");
    err.hidden = true;
    const fd = new FormData(e.target);
    const resp = await fetch("/api/auth/login", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({
            username: fd.get("username"),
            password: fd.get("password")
        })
    });
    const data = await resp.json().catch(() => ({}));
    if (!resp.ok) {
        err.textContent = data.detail || "Sign in failed.";
        err.hidden = false;
        return;
    }
    window.location.href = "/dashboard";
});
