(async function () {
    const resp = await fetch("/api/challenges");
    if (!resp.ok) return;
    const data = await resp.json();
    const s = data.summary;
    document.getElementById("stat-solved").textContent = s.solved + " / " + s.total_challenges;
    document.getElementById("stat-marks").textContent = s.total_best_marks.toFixed(2) + " / " + s.total_max_marks;

    const banner = document.getElementById("exec-banner");
    if (!s.execution_enabled) {
        banner.textContent = "Code execution is currently paused by an administrator. You can still read problems and edit drafts.";
        banner.hidden = false;
    } else if (s.exec_mode === "disabled") {
        banner.textContent = "Sandbox execution is disabled in this environment until M13 isolation gates pass. Editing and autosave are active.";
        banner.hidden = false;
    }

    const items = data.challenges;
    const resumeTarget = items.find(c => c.has_draft && !c.ever_accepted) || items.find(c => !c.ever_accepted);
    if (resumeTarget) {
        const cta = document.getElementById("resume-cta");
        cta.href = "/challenges/" + encodeURIComponent(resumeTarget.id);
        cta.textContent = "Open " + resumeTarget.id;
        cta.hidden = false;
    }

    const listEl = document.getElementById("challenge-list");
    const qEl = document.getElementById("filter-q");
    const stEl = document.getElementById("filter-status");

    function render() {
        const q = qEl.value.trim().toLowerCase();
        const st = stEl.value;
        listEl.textContent = "";
        const filtered = items.filter(c => {
            if (st === "accepted" && !c.ever_accepted) return false;
            if (st === "remaining" && c.ever_accepted) return false;
            if (q && !(c.id.toLowerCase().includes(q) || c.title.toLowerCase().includes(q))) return false;
            return true;
        });
        if (!filtered.length) {
            const empty = document.createElement("div");
            empty.className = "card muted";
            empty.textContent = "No challenges match the selected filter.";
            listEl.appendChild(empty);
            return;
        }
        for (const c of filtered) {
            const card = document.createElement("div");
            card.className = "challenge-item";

            const left = document.createElement("div");
            const title = document.createElement("div");
            title.style.fontWeight = "700";
            title.textContent = c.id + " (Q" + c.question + ") — " + c.title;
            const sub = document.createElement("div");
            sub.className = "muted";
            sub.textContent = "Exp " + c.experiment + " · " + c.test_count + " tests · Best: " + c.best_marks.toFixed(2) + "/" + c.marks;
            left.appendChild(title);
            left.appendChild(sub);

            const right = document.createElement("div");
            right.className = "row";
            const badge = document.createElement("span");
            badge.className = "badge " + (c.ever_accepted ? "badge-pass" : (c.latest_status ? "badge-err" : ""));
            badge.textContent = c.ever_accepted ? "ACCEPTED" : (c.latest_status || (c.has_draft ? "DRAFT" : "NOT STARTED"));
            const link = document.createElement("a");
            link.className = "btn";
            link.href = "/challenges/" + encodeURIComponent(c.id);
            link.textContent = "Open";
            right.appendChild(badge);
            right.appendChild(link);

            card.appendChild(left);
            card.appendChild(right);
            listEl.appendChild(card);
        }
    }

    qEl.addEventListener("input", render);
    stEl.addEventListener("change", render);
    render();
})();
