#!/usr/bin/env sh
set -eu
cd "$(dirname "$0")/.."
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -fsanitize=address,undefined main/protocol.c tests/protocol_tests.c -lm -o "$TMP/protocol_tests"
"$TMP/protocol_tests"
python3 - "$TMP/dashboard.js" <<'PY'
from pathlib import Path
import sys, re
html=Path("main/index.html").read_text()
js=re.search(r"<script>(.*?)</script>",html,re.S).group(1)
Path(sys.argv[1]).write_text(js)
ids=set(re.findall(r'\bid="([^"]+)"',html))
refs=set(re.findall(r'byId\("([^"]+)"\)',js))
missing=refs-ids
assert not missing, missing
assert 'innerHTML' not in js, 'Untrusted filenames must not be inserted as HTML'
print("Dashboard: all static element IDs resolve; no innerHTML.")
PY
if command -v node >/dev/null; then node --check "$TMP/dashboard.js"; echo "Dashboard JS syntax passed."; fi
