(function () {
    const csrf = document.getElementById("toggle-exec-btn").dataset.csrf;
    let execEnabled = true;

    async function load() {
        const resp = await fetch("/api/admin/overview");
        if (!resp.ok) return;
        const data = await resp.json();
        execEnabled = data.execution_enabled;
        const tbtn = document.getElementById("toggle-exec-btn");
        tbtn.textContent = execEnabled ? "Pause Execution (Kill-Switch)" : "Resume Execution";

        const tbody = document.getElementById("users-tbody");
        tbody.textContent = "";
        for (const u of data.users) {
            const tr = document.createElement("tr");
            for (const val of [u.username, u.display_name, u.cohort || "-", u.role, u.is_active ? "Active" : "Disabled"]) {
                const td = document.createElement("td");
                td.textContent = val;
                tr.appendChild(td);
            }
            const tdAct = document.createElement("td");
            const b = document.createElement("button");
            b.type = "button";
            b.textContent = u.is_active ? "Disable" : "Enable";
            b.addEventListener("click", async () => {
                await fetch("/api/admin/users/" + u.id + "/toggle-active", {
                    method: "POST",
                    headers: { "X-CSRF-Token": csrf }
                });
                load();
            });
            tdAct.appendChild(b);
            tr.appendChild(tdAct);
            tbody.appendChild(tr);
        }
    }

    document.getElementById("toggle-exec-btn").addEventListener("click", async () => {
        await fetch("/api/admin/execution/toggle", {
            method: "POST",
            headers: { "Content-Type": "application/json", "X-CSRF-Token": csrf },
            body: JSON.stringify({ enabled: !execEnabled })
        });
        load();
    });

    document.getElementById("invite-form").addEventListener("submit", async (e) => {
        e.preventDefault();
        const fd = new FormData(e.target);
        const resp = await fetch("/api/admin/invites", {
            method: "POST",
            headers: { "Content-Type": "application/json", "X-CSRF-Token": csrf },
            body: JSON.stringify({
                cohort: fd.get("cohort") || null,
                max_uses: Number(fd.get("max_uses") || 1),
                note: fd.get("note") || ""
            })
        });
        const data = await resp.json();
        if (resp.ok) {
            const el = document.getElementById("invite-result");
            el.textContent = "Invite code (copy now): " + data.invite_code;
            el.hidden = false;
        }
    });

    load();
})();
