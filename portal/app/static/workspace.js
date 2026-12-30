const cfg = JSON.parse(document.getElementById("labcheck-workspace-config").textContent);
const saveStatusEl = document.getElementById("save-status");
const conflictEl = document.getElementById("conflict-banner");
const outputEl = document.getElementById("output-panel");
const historyEl = document.getElementById("history-list");
const stdinEl = document.getElementById("custom-stdin");
const runBtn = document.getElementById("run-btn");
const submitBtn = document.getElementById("submit-btn");
const resetBtn = document.getElementById("reset-btn");
const downloadBtn = document.getElementById("download-btn");
const fallbackTextarea = document.getElementById("editor-fallback");
const containerEl = document.getElementById("editor-container");

let starterCode = "";
let draftVersion = 0;
let editorView = null;
let saveTimer = null;
const localKey = `labcheck_draft:${cfg.userId}:${cfg.challengeId}`;

function getCode() {
    return editorView ? editorView.state.doc.toString() : fallbackTextarea.value;
}

function setCode(text) {
    if (editorView) {
        editorView.dispatch({
            changes: { from: 0, to: editorView.state.doc.length, insert: text }
        });
    } else {
        fallbackTextarea.value = text;
    }
}

function onCodeChanged() {
    saveStatusEl.textContent = "Unsaved";
    try {
        localStorage.setItem(localKey, getCode());
    } catch (_) {}
    if (saveTimer) clearTimeout(saveTimer);
    saveTimer = setTimeout(() => saveDraft(false), 1200);
}

async function initEditor(initialCode) {
    fallbackTextarea.value = initialCode;
    fallbackTextarea.addEventListener("input", onCodeChanged);
    try {
        // Single bundle only: separate bundles embed duplicate
        // @codemirror/state instances and EditorView construction fails
        // instanceof checks (found via Playwright, Gate M14-C).
        const { basicSetup, EditorView, cpp } = await import(
            "/static/vendor/codemirror/codemirror.bundle.mjs"
        );
        const host = document.createElement("div");
        editorView = new EditorView({
            doc: initialCode,
            extensions: [
                basicSetup,
                cpp(),
                EditorView.theme({
                    "&": { backgroundColor: "#0b0e14", color: "#f1f4fa" },
                    ".cm-gutters": { backgroundColor: "#11151e", color: "#9aa4b8", borderRight: "1px solid #262d3a" }
                }, { dark: true }),
                EditorView.updateListener.of((u) => {
                    if (u.docChanged) onCodeChanged();
                }),
            ],
            parent: host,
        });
        // Only swap out the textarea fallback after construction succeeds.
        containerEl.replaceChildren(host);
    } catch (err) {
        // Progressive enhancement: keep accessible textarea fallback
        console.error("CodeMirror failed to load; using textarea fallback", err);
        editorView = null;
    }
}

async function saveDraft(forceOverwrite) {
    saveStatusEl.textContent = "Saving...";
    const resp = await fetch(`/api/challenges/${encodeURIComponent(cfg.challengeId)}/draft`, {
        method: "PUT",
        headers: {
            "Content-Type": "application/json",
            "X-CSRF-Token": cfg.csrfToken,
        },
        body: JSON.stringify({
            source_code: getCode(),
            expected_version: forceOverwrite ? null : draftVersion,
        }),
    });
    if (resp.status === 409) {
        conflictEl.hidden = false;
        saveStatusEl.textContent = "Conflict";
        return false;
    }
    if (!resp.ok) {
        saveStatusEl.textContent = "Save failed";
        return false;
    }
    const data = await resp.json();
    draftVersion = data.version;
    conflictEl.hidden = true;
    saveStatusEl.textContent = `Saved v${draftVersion}`;
    return true;
}

function renderAlert(cls, title, bodyText) {
    const box = document.createElement("div");
    box.className = `alert ${cls}`;
    const strong = document.createElement("strong");
    strong.textContent = title;
    box.appendChild(strong);
    if (bodyText) {
        const p = document.createElement("div");
        p.textContent = bodyText;
        box.appendChild(p);
    }
    return box;
}

function renderDiagnostics(diag, hints) {
    const wrap = document.createElement("div");
    wrap.className = "stack";
    if (hints && hints.length) {
        const hBox = document.createElement("div");
        hBox.className = "alert alert-warn";
        const t = document.createElement("strong");
        t.textContent = "Compiler Hints:";
        hBox.appendChild(t);
        const ul = document.createElement("ul");
        for (const h of hints) {
            const li = document.createElement("li");
            li.textContent = h;
            ul.appendChild(li);
        }
        hBox.appendChild(ul);
        wrap.appendChild(hBox);
    }
    if (diag) {
        const pre = document.createElement("pre");
        pre.className = "mono";
        pre.textContent = diag;
        wrap.appendChild(pre);
    }
    return wrap;
}

async function loadHistory() {
    const resp = await fetch(`/api/challenges/${encodeURIComponent(cfg.challengeId)}/attempts`);
    if (!resp.ok) return;
    const data = await resp.json();
    historyEl.textContent = "";
    if (!data.attempts.length) {
        historyEl.textContent = "No submitted attempts yet.";
        return;
    }
    for (const a of data.attempts) {
        const row = document.createElement("div");
        row.className = "challenge-item";
        const info = document.createElement("div");
        info.textContent = `#${a.attempt_no} · ${a.status} · ${a.passed_tests}/${a.total_tests} (${a.earned_marks.toFixed(2)}/${a.max_marks})`;
        const loadBtn = document.createElement("button");
        loadBtn.type = "button";
        loadBtn.textContent = "Load Code";
        loadBtn.addEventListener("click", async () => {
            const r = await fetch(`/api/attempts/${a.id}`);
            if (!r.ok) return;
            const d = await r.json();
            setCode(d.attempt.source_code);
            onCodeChanged();
        });
        row.appendChild(info);
        row.appendChild(loadBtn);
        historyEl.appendChild(row);
    }
}

runBtn.addEventListener("click", async () => {
    runBtn.disabled = true;
    submitBtn.disabled = true;
    outputEl.textContent = "";
    outputEl.appendChild(renderAlert("", "Running...", "Compiling and executing with provided stdin."));
    try {
        const resp = await fetch(`/api/challenges/${encodeURIComponent(cfg.challengeId)}/run`, {
            method: "POST",
            headers: {
                "Content-Type": "application/json",
                "X-CSRF-Token": cfg.csrfToken,
            },
            body: JSON.stringify({
                source_code: getCode(),
                stdin_text: stdinEl.value,
            }),
        });
        const data = await resp.json().catch(() => ({}));
        outputEl.textContent = "";
        if (!resp.ok) {
            outputEl.appendChild(renderAlert("alert-err", "Run Unavailable", data.detail || "Execution failed."));
            return;
        }
        if (!data.compiled_ok) {
            outputEl.appendChild(renderAlert("alert-err", "Compilation Failed", ""));
            outputEl.appendChild(renderDiagnostics(data.compile_diagnostics, data.hints));
            return;
        }
        const statusTxt = data.timed_out
            ? `Time Limit Exceeded (${data.elapsed_ms} ms)`
            : `Exited ${data.exit_code} (${data.elapsed_ms} ms)`;
        outputEl.appendChild(renderAlert(data.exit_code === 0 && !data.timed_out ? "alert-pass" : "alert-warn", "Run Completed", statusTxt));
        if (data.compile_diagnostics) {
            outputEl.appendChild(renderDiagnostics(data.compile_diagnostics, data.hints));
        }
        const outPre = document.createElement("pre");
        outPre.className = "mono";
        outPre.textContent = data.stdout || "(empty stdout)";
        outputEl.appendChild(outPre);
        if (data.stderr) {
            const errPre = document.createElement("pre");
            errPre.className = "mono";
            errPre.textContent = "stderr:\n" + data.stderr;
            outputEl.appendChild(errPre);
        }
        if (data.artifact_name) {
            outputEl.appendChild(renderAlert("", `Artifact ${data.artifact_name} (${data.artifact_status})`, data.artifact_preview || ""));
        }
    } finally {
        runBtn.disabled = false;
        submitBtn.disabled = false;
    }
});

submitBtn.addEventListener("click", async () => {
    runBtn.disabled = true;
    submitBtn.disabled = true;
    await saveDraft(false);
    outputEl.textContent = "";
    outputEl.appendChild(renderAlert("", "Evaluating...", "Running official test cases."));
    try {
        const resp = await fetch(`/api/challenges/${encodeURIComponent(cfg.challengeId)}/submit`, {
            method: "POST",
            headers: {
                "Content-Type": "application/json",
                "X-CSRF-Token": cfg.csrfToken,
            },
            body: JSON.stringify({ source_code: getCode() }),
        });
        const data = await resp.json().catch(() => ({}));
        outputEl.textContent = "";
        if (!resp.ok) {
            outputEl.appendChild(renderAlert("alert-err", "Submission Error", data.detail || "Evaluation failed."));
            return;
        }
        const cls = data.status === "ACCEPTED" ? "alert-pass" : (data.status === "PARTIAL" ? "alert-warn" : "alert-err");
        outputEl.appendChild(renderAlert(cls, `Attempt #${data.attempt_no}: ${data.status}`, data.summary));
        if (data.compile_diagnostics) {
            outputEl.appendChild(renderDiagnostics(data.compile_diagnostics, data.hints));
        }
        for (const t of data.tests || []) {
            const tc = document.createElement("div");
            tc.className = "challenge-item";
            const left = document.createElement("span");
            left.textContent = `Test ${t.test_index}: ${t.status}`;
            const right = document.createElement("span");
            right.className = "muted";
            right.textContent = t.safe_detail;
            tc.appendChild(left);
            tc.appendChild(right);
            outputEl.appendChild(tc);
        }
        await loadHistory();
    } finally {
        runBtn.disabled = false;
        submitBtn.disabled = false;
    }
});

resetBtn.addEventListener("click", () => {
    if (!window.confirm("Reset the editor to the starter C template? Unsubmitted edits will be replaced.")) return;
    setCode(starterCode);
    onCodeChanged();
});

downloadBtn.addEventListener("click", () => {
    const blob = new Blob([getCode()], { type: "text/x-csrc;charset=utf-8" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = `${cfg.challengeId}.c`;
    a.click();
    URL.revokeObjectURL(url);
});

(async function bootstrap() {
    const resp = await fetch(`/api/challenges/${encodeURIComponent(cfg.challengeId)}`);
    if (!resp.ok) return;
    const data = await resp.json();
    starterCode = data.challenge.starter_code;
    draftVersion = data.draft.version;
    if (data.challenge.samples && data.challenge.samples.length && !stdinEl.value) {
        stdinEl.value = data.challenge.samples[0].stdin_text || "";
    }
    let initial = data.draft.source_code;
    if (!data.draft.is_persisted) {
        try {
            const localSaved = localStorage.getItem(localKey);
            if (localSaved && localSaved !== initial) initial = localSaved;
        } catch (_) {}
    }
    await initEditor(initial);
    saveStatusEl.textContent = data.draft.is_persisted ? `Saved v${draftVersion}` : "Starter";
    await loadHistory();
})();
