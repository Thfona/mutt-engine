"""Decides whether CI has to compile the engine and run its tests. See docs/specs/mutt.md section 7.3.

Reads the paths of the changed files, one in each line, and prints "code=true" or "code=false". Only files that neither
the build nor a test reads are listed here. Everything else counts, so a new kind of file is never skipped by mistake.
Most of the wiki counts too: tests run its examples and follow its tutorial, and mutt_mcp contains its pages.
"""

import re
import sys

UNUSED = re.compile(
    r"docs/[^/]+\.md|docs/specs/.+\.md|docs/requirements\.txt|zensical\.toml|README\.md|AGENTS\.md|\.vscode/.+"
    r"|\.github/dependabot\.yml|\.github/pull_request_template\.md|\.github/workflows/wiki\.yml")


def needs_build(paths):
    return not paths or any(not UNUSED.fullmatch(path) for path in paths)


if __name__ == "__main__":
    print("code=true" if needs_build(sys.stdin.read().splitlines()) else "code=false")
