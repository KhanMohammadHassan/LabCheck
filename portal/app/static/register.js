document.getElementById("reg-form").addEventListener("submit", async function (e) {
    e.preventDefault();
    const err = document.getElementById("reg-error");
    err.hidden = true;
    const fd = new FormData(e.target);
    const resp = await fetch("/api/auth/register", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({
            invite_code: fd.get("invite_code"),
            username: fd.get("username"),
            display_name: fd.get("display_name"),
            email: fd.get("email") || null,
            roll_no: fd.get("roll_no") || null,
            password: fd.get("password")
        })
    });
    const data = await resp.json().catch(() => ({}));
    if (!resp.ok) {
        err.textContent = data.detail || "Registration failed.";
        err.hidden = false;
        return;
    }
    window.location.href = "/dashboard";
});
