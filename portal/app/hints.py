from __future__ import annotations


_DIAG_HINTS: list[tuple[str, str]] = [
    ("expected ';' before", "Check the line above the error: a semicolon (;) is likely missing."),
    ("undeclared (first use", "Declare the variable with its type (e.g., int, double, char) or check spelling/case."),
    ("return type of 'main' is not 'int'", "C11 requires `int main(void)` returning `0`, not `void main()`."),
    ("implicit declaration of function", "Include the required header (e.g., `<stdio.h>`, `<math.h>`, `<string.h>`) or declare the function before calling it."),
    ("format '%", "Check that your `printf`/`scanf` format specifier matches the argument type, and remember `&` for `scanf` scalar variables."),
    ("too few arguments to function", "Verify the number of arguments passed to the function matches its signature."),
    ("control reaches end of non-void function", "Make sure every code path in a non-void function ends with `return ...;`."),
]


def extract_beginner_hints(diagnostics: str) -> list[str]:
    if not diagnostics:
        return []
    lower = diagnostics.replace("\u2018", "'").replace("\u2019", "'").lower()
    hints: list[str] = []
    for needle, msg in _DIAG_HINTS:
        if needle in lower and msg not in hints:
            hints.append(msg)
    return hints[:3]
