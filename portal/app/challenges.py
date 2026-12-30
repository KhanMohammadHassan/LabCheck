from __future__ import annotations

import re
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class SampleCase:
    index: int
    stdin_text: str
    expected_stdout: str


@dataclass(frozen=True)
class ChallengePublic:
    id: str
    experiment: int
    question: str
    title: str
    marks: int
    comparator: str
    float_tolerance: float | None
    output_mode: str
    file_checks: tuple[str, ...]
    test_count: int
    timeout_ms: int
    memory_limit_mb: int
    output_limit_bytes: int
    max_open_fds: int
    source_status: str
    official_question: str
    labcheck_task: str
    concepts: str
    input_format: str
    constraints: str
    output_format: str
    file_contract: str
    marks_note: str
    source_note: str
    samples: tuple[SampleCase, ...]
    starter_code: str


_SECTION_HEADERS = {
    "Official question": "official_question",
    "LabCheck task": "labcheck_task",
    "Concepts practised": "concepts",
    "Input format": "input_format",
    "Constraints": "constraints",
    "Output format": "output_format",
    "Declared file artifact check (byte-for-byte)": "file_contract",
    "Sample": "sample_note",
    "Marks": "marks_note",
}


def _parse_problem_sections(text: str) -> dict[str, str]:
    lines = text.splitlines()
    sections: dict[str, list[str]] = {}
    current = "official_question"
    i = 0
    while i < len(lines):
        line = lines[i].rstrip()
        if i + 1 < len(lines) and re.fullmatch(r"-{3,}", lines[i + 1].strip()) and line in _SECTION_HEADERS:
            current = _SECTION_HEADERS[line]
            sections.setdefault(current, [])
            i += 2
            continue
        sections.setdefault(current, []).append(lines[i])
        i += 1
    return {k: "\n".join(v).strip() for k, v in sections.items()}


def _default_starter_code(ch_id: str, title: str, output_mode: str, file_checks: tuple[str, ...]) -> str:
    extra = ""
    if output_mode == "stdout_files" and file_checks:
        extra = f"/* Required output file: {', '.join(file_checks)} */\n"
    return (
        f"/* {ch_id}: {title} */\n"
        f"{extra}"
        "#include <stdio.h>\n\n"
        "int main(void)\n"
        "{\n"
        "    /* Write your C11 solution here */\n"
        "    return 0;\n"
        "}\n"
    )


def load_public_challenges(
    challenges_dir: Path,
    enabled_ids: frozenset[str] | None = None,
) -> dict[str, ChallengePublic]:
    """Load student-safe challenge metadata, problem text, and samples. Never reads reference.c or tests/."""
    items: list[ChallengePublic] = []
    if not challenges_dir.is_dir():
        return {}

    for meta_path in sorted(challenges_dir.glob("experiment_*/Q*/meta.cfg")):
        bundle_dir = meta_path.parent
        meta: dict[str, str] = {}
        for raw in meta_path.read_text(encoding="utf-8", errors="replace").splitlines():
            line = raw.strip()
            if not line or line.startswith("#") or "=" not in line:
                continue
            k, v = line.split("=", 1)
            meta[k.strip()] = v.strip()

        cid = meta["id"]
        if enabled_ids is not None and cid not in enabled_ids:
            continue

        file_cnt = int(meta.get("file_check_count", "0"))
        file_checks = tuple(meta[f"file_check_{idx:02d}"] for idx in range(1, file_cnt + 1))
        problem_raw = (bundle_dir / "problem.txt").read_text(encoding="utf-8", errors="replace")
        sec = _parse_problem_sections(problem_raw)
        source_note = (bundle_dir / "source_note.txt").read_text(encoding="utf-8", errors="replace").strip()

        sample_cnt = int(meta.get("sample_count", "0"))
        samples: list[SampleCase] = []
        for s_idx in range(1, sample_cnt + 1):
            s_in = (bundle_dir / "samples" / f"{s_idx:02d}.in").read_text(encoding="utf-8", errors="replace")
            s_out = (bundle_dir / "samples" / f"{s_idx:02d}.out").read_text(encoding="utf-8", errors="replace")
            samples.append(SampleCase(index=s_idx, stdin_text=s_in, expected_stdout=s_out))

        float_tol = float(meta["float_tolerance"]) if "float_tolerance" in meta else None
        output_mode = meta.get("output_mode", "stdout")

        items.append(
            ChallengePublic(
                id=cid,
                experiment=int(meta["experiment"]),
                question=meta["question"],
                title=meta["title"],
                marks=int(meta["marks"]),
                comparator=meta["comparator"],
                float_tolerance=float_tol,
                output_mode=output_mode,
                file_checks=file_checks,
                test_count=int(meta["test_count"]),
                timeout_ms=int(meta.get("timeout_ms", "1000")),
                memory_limit_mb=int(meta.get("memory_limit_mb", "256")),
                output_limit_bytes=int(meta.get("output_limit_bytes", "65536")),
                max_open_fds=int(meta.get("max_open_fds", "64")),
                source_status=meta.get("source_status", "generated"),
                official_question=sec.get("official_question", ""),
                labcheck_task=sec.get("labcheck_task", ""),
                concepts=sec.get("concepts", ""),
                input_format=sec.get("input_format", ""),
                constraints=sec.get("constraints", ""),
                output_format=sec.get("output_format", ""),
                file_contract=sec.get("file_contract", ""),
                marks_note=sec.get("marks_note", ""),
                source_note=source_note,
                samples=tuple(samples),
                starter_code=_default_starter_code(cid, meta["title"], output_mode, file_checks),
            )
        )

    items.sort(key=lambda c: (c.experiment, c.id))
    return {c.id: c for c in items}
