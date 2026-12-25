#!/usr/bin/env python3
"""Fails if a public engine header includes a third-party header or names a third-party type (ARC-004, PHY-002).

Also checks that a module includes only the modules allowed by docs/specs/mutt.md section 1.1, in the public and
private code of its libraries and programs. Tests and benchmarks may use more.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

THIRD_PARTY_INCLUDE = re.compile(
    r'#\s*include\s*[<"](SDL3|SDL3_[a-z]+|SDL\.h|box2d|lua|lauxlib|lualib|nlohmann|imgui|catch2|ft2build|freetype|harfbuzz|hb)', re.IGNORECASE)
THIRD_PARTY_NAME = re.compile(r'\b(SDL_[A-Za-z]\w*|TTF_\w+|MIX_\w+|FT_\w+|hb_\w+|b2[A-Z]\w*|lua_State|nlohmann|ImGui\w*|ImVec\w*)\b')
MUTT_INCLUDE = re.compile(r'#\s*include\s*[<"]mutt/([a-z]+)/')

BASE = {"basenji", "beagle"}
CORE = BASE | {"collie", "labrador", "corgi"}
RUNTIME = CORE | {"newfoundland", "vizsla", "dalmatian", "boxer", "husky", "dachshund", "poodle", "greyhound", "basset",
                  "papillon", "bloodhound", "engine"}
ALLOWED = {
    "basenji": set(),
    "beagle": {"basenji"},
    "newfoundland": BASE,
    "collie": BASE,
    "labrador": BASE | {"newfoundland", "collie"},
    "corgi": BASE | {"collie", "labrador"},
    "vizsla": BASE | {"newfoundland", "collie", "corgi"},
    "dalmatian": CORE | {"newfoundland"},
    "boxer": BASE | {"collie", "corgi"},
    "husky": CORE,
    "dachshund": CORE | {"dalmatian", "boxer"},
    "poodle": CORE | {"dalmatian"},
    "greyhound": BASE | {"newfoundland", "collie", "corgi"},
    "basset": CORE | {"newfoundland"},
    "papillon": CORE | {"vizsla", "dalmatian"},
    "bloodhound": BASE | {"collie", "corgi", "dachshund"},
    "bernard": BASE | {"newfoundland", "collie", "labrador"},
    # Its program knows the engine, which says what kinds of assets there are. Its library does not.
    "bernard/app": BASE | {"newfoundland", "collie", "labrador", "engine"},
    "whippet": RUNTIME,
    "shepherd": RUNTIME | {"bernard"},
    "kelpie": RUNTIME | {"shepherd"},
    "terrier": RUNTIME,
}


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group().count("\n"), text, flags=re.DOTALL)
    return re.sub(r"//[^\n]*", "", text)


def main() -> int:
    problems = []
    headers = sorted(ROOT.glob("modules/*/include/**/*.h")) + sorted(ROOT.glob("engine/include/**/*.h"))
    for path in headers:
        for number, line in enumerate(strip_comments(path.read_text(encoding="utf-8")).splitlines(), 1):
            for pattern in (THIRD_PARTY_INCLUDE, THIRD_PARTY_NAME):
                match = pattern.search(line)
                if match:
                    problems.append(f"{path.relative_to(ROOT)}:{number}: third-party name {match.group()}")

    for breed in sorted({name.split("/")[0] for name in ALLOWED}):
        for folder in ("include", "src", "ui", "app", "launcher"):
            allowed = ALLOWED.get(f"{breed}/{folder}", ALLOWED[breed])
            for path in sorted((ROOT / "modules" / breed / folder).rglob("*")):
                if path.suffix not in (".h", ".cpp"):
                    continue
                for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
                    match = MUTT_INCLUDE.search(line)
                    if match and match.group(1) != breed and match.group(1) not in allowed:
                        problems.append(
                            f"{path.relative_to(ROOT)}:{number}: {breed} may not depend on {match.group(1)}")

    for problem in problems:
        print(problem)
    print(f"Checked {len(headers)} public headers: {len(problems)} problem(s)")
    return 1 if problems or not headers else 0


if __name__ == "__main__":
    sys.exit(main())
