#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
#
# Check for integer +, -, or * expressions whose result is widened to a
# floating-point type (implicitly or via an explicit cast) rather than widening
# operands first. Closes clang-tidy's blind spot on floating-point targets.
#
# Pure integer-literal expressions (e.g. `2 * 3`) are excluded.
#
# Usage:
#   ./tools/check-float-widening.sh [-p build_dir] [-j jobs] [file...]
#   ./tools/check-float-widening.sh [-p build_dir] [-j jobs] --changed <ref>
#   ./tools/check-float-widening.sh --standalone <file...> [-- compiler-flags...]
#
# Runs one clang-query process per file because ClangTool::buildASTs retains all
# ASTs in a single invocation simultaneously (~0.8-1.2 GB per C++26 module TU).
# Requires: clang-query-22 (from clang-tools-22), python3, and a populated
# compile_commands.json with up-to-date C++26 module BMIs (except --standalone).

set -euo pipefail

REPO_ROOT="$(git rev-parse --show-toplevel 2>/dev/null || pwd)"
BUILD_DIR="build"
JOBS="$(nproc 2>/dev/null || echo 1)"
CHANGED_REF=""
STANDALONE=false
CLANG_QUERY="${CLANG_QUERY_BINARY:-}"
FILES=()
EXTRA_ARGS=()

while [[ $# -gt 0 ]]; do
  case "$1" in
    -h|--help)
      sed -n '4,18p' "$0" | sed 's/^# \{0,1\}//'
      exit 0
      ;;
    -p)
      BUILD_DIR="$2"
      shift 2
      ;;
    -j)
      JOBS="$2"
      shift 2
      ;;
    --changed)
      CHANGED_REF="$2"
      shift 2
      ;;
    --standalone)
      STANDALONE=true
      shift
      ;;
    --)
      shift
      EXTRA_ARGS=("$@")
      break
      ;;
    *)
      FILES+=("$1")
      shift
      ;;
  esac
done

if [[ -z "${CLANG_QUERY}" ]]; then
  for candidate in /usr/lib/llvm-22/bin/clang-query clang-query-22 clang-query; do
    if command -v "${candidate}" >/dev/null 2>&1; then
      CLANG_QUERY="$(command -v "${candidate}")"
      break
    fi
  done
fi

if [[ -z "${CLANG_QUERY}" ]]; then
  echo "Error: clang-query not found (install clang-tools-22 or set CLANG_QUERY_BINARY)." >&2
  exit 1
fi

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "${TMP_DIR}"' EXIT

QUERY_FILE="${TMP_DIR}/float_widening.query"
cat > "${QUERY_FILE}" <<'EOF'
set output diag
match castExpr(
  isExpansionInMainFile(),
  unless(hasParent(explicitCastExpr())),
  hasType(realFloatingPointType()),
  hasSourceExpression(
    ignoringParenImpCasts(
      binaryOperator(
        hasAnyOperatorName("*", "+", "-"),
        hasType(isInteger()),
        hasEitherOperand(unless(ignoringParenImpCasts(integerLiteral())))
      )
    )
  )
)
EOF

if [[ "${STANDALONE}" == true ]]; then
  if [[ -n "${CHANGED_REF}" ]]; then
    echo "Error: --standalone and --changed cannot be combined." >&2
    exit 1
  fi
  if [[ ${#FILES[@]} -eq 0 ]]; then
    echo "Error: --standalone requires at least one source file." >&2
    exit 1
  fi
  OUT_FILE="${TMP_DIR}/standalone.out"
  ERR_FILE="${TMP_DIR}/standalone.err"
  if ! "${CLANG_QUERY}" -f "${QUERY_FILE}" "${FILES[@]}" -- "${EXTRA_ARGS[@]}" >"${OUT_FILE}" 2>"${ERR_FILE}"; then
    grep -vE '^\[[0-9]+/[0-9]+\] Processing file ' "${ERR_FILE}" >&2 || true
    echo "Error: clang-query failed while parsing standalone input." >&2
    exit 2
  fi
  REAL_ERR="$(grep -vE '^\[[0-9]+/[0-9]+\] Processing file ' "${ERR_FILE}" || true)"
  if [[ -n "${REAL_ERR}" ]]; then
    printf '%s\n' "${REAL_ERR}" >&2
    if grep -qE '(: (fatal )?error: |^Error while processing )' <<< "${REAL_ERR}"; then
      echo "Error: clang-query encountered parse errors." >&2
      exit 2
    fi
  fi
  if grep -qE '(: Error parsing |^Matcher not found: )' "${OUT_FILE}"; then
    cat "${OUT_FILE}" >&2
    echo "Error: clang-query failed to parse matcher." >&2
    exit 2
  fi
  MATCH_COUNT="$( (grep -E '^Match #[0-9]+:$' "${OUT_FILE}" || true) | wc -l )"
  if [[ "${MATCH_COUNT}" -gt 0 ]]; then
    cat "${OUT_FILE}"
    echo "❌ Found ${MATCH_COUNT} integer arithmetic expression(s) widened to floating point." >&2
    exit 1
  fi
  echo "✅ No integer arithmetic widened to floating point (checked ${#FILES[@]} file(s))."
  exit 0
fi

cd "${REPO_ROOT}"
if [[ ! -f "${BUILD_DIR}/compile_commands.json" ]]; then
  echo "Error: ${BUILD_DIR}/compile_commands.json not found." >&2
  exit 1
fi

if [[ -n "${CHANGED_REF}" ]]; then
  if [[ ${#FILES[@]} -gt 0 ]]; then
    echo "Error: --changed cannot be combined with explicit file arguments." >&2
    exit 1
  fi
  CHANGED_LIST="${TMP_DIR}/changed.txt"
  python3 - "${REPO_ROOT}" "${BUILD_DIR}" "${CHANGED_REF}" > "${CHANGED_LIST}" <<'PY'
import json
import os
import subprocess
import sys

repo_root = os.path.realpath(sys.argv[1])
build_dir = os.path.realpath(sys.argv[2])
base_ref = sys.argv[3]
gb_prefix = os.path.join(repo_root, "gb") + os.sep

diff = subprocess.run(
    ["git", "diff", "--name-only", "--diff-filter=d", f"{base_ref}...HEAD"],
    cwd=repo_root,
    capture_output=True,
    text=True,
    check=False,
)
if diff.returncode != 0:
    sys.stderr.write(diff.stderr)
    sys.exit(2)

with open(os.path.join(build_dir, "compile_commands.json"), encoding="utf-8") as f:
    compiled = {
        os.path.realpath(entry["file"])
        for entry in json.load(f)
        if entry.get("file")
    }

selected = []
skipped = []
for rel in diff.stdout.splitlines():
    if not rel.endswith((".cc", ".cppm")):
        continue
    full = os.path.realpath(os.path.join(repo_root, rel))
    if not full.startswith(gb_prefix) or not os.path.isfile(full):
        continue
    if full in compiled:
        selected.append(full)
    else:
        skipped.append(rel)

if skipped:
    sys.stderr.write(
        "Note: skipping changed file(s) absent from compile_commands.json: "
        + ", ".join(sorted(skipped))
        + "\n"
    )
if selected:
    print("\n".join(sorted(set(selected))))
PY
  mapfile -t FILES < "${CHANGED_LIST}"
  if [[ ${#FILES[@]} -eq 0 ]]; then
    echo "✅ No changed gb/ C++ files to check for float widening."
    exit 0
  fi
elif [[ ${#FILES[@]} -eq 0 ]]; then
  mapfile -t FILES < <(python3 - "${REPO_ROOT}" "${BUILD_DIR}" <<'PY'
import json
import os
import sys

repo_root = os.path.realpath(sys.argv[1])
build_dir = os.path.realpath(sys.argv[2])
gb_prefix = os.path.join(repo_root, "gb") + os.sep
with open(os.path.join(build_dir, "compile_commands.json"), encoding="utf-8") as f:
    db = json.load(f)
seen = sorted({
    os.path.realpath(entry["file"])
    for entry in db
    if os.path.realpath(entry.get("file", "")).startswith(gb_prefix)
    and entry.get("file", "").endswith((".cc", ".cppm"))
})
print("\n".join(seen))
PY
  )
fi

if [[ ${#FILES[@]} -eq 0 ]]; then
  echo "Error: no translation units selected under gb/." >&2
  exit 1
fi

# Run one clang-query process per file in parallel so ClangTool::buildASTs never
# holds multiple C++26 module ASTs resident at once, and stream each file's
# output as it finishes so matches, parse errors, and OOM kills surface promptly.
python3 - "${CLANG_QUERY}" "${BUILD_DIR}" "${QUERY_FILE}" "${JOBS}" "${REPO_ROOT}" "${FILES[@]}" <<'PY'
import concurrent.futures
import os
import re
import signal
import subprocess
import sys

clang_query, build_dir, query_file, jobs_s, repo_root = sys.argv[1:6]
files = sys.argv[6:]
jobs = max(1, int(jobs_s))
match_re = re.compile(r'^Match #\d+:$', re.MULTILINE)
err_re = re.compile(r'(: (?:fatal )?error: |^Error while processing )', re.MULTILINE)
query_err_re = re.compile(r'(: Error parsing |^Matcher not found: )', re.MULTILINE)
prefix = repo_root.rstrip(os.sep) + os.sep

def run_file(path):
    proc = subprocess.run(
        [clang_query, "-p", build_dir, "-f", query_file, path],
        capture_output=True,
        text=True,
        check=False,
    )
    return path, proc.returncode, proc.stdout, proc.stderr.strip()

failed = False
matches = 0
done = 0
total = len(files)
with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
    futures = [pool.submit(run_file, path) for path in files]
    for fut in concurrent.futures.as_completed(futures):
        path, rc, stdout, stderr = fut.result()
        done += 1
        rel = os.path.realpath(path).removeprefix(prefix)
        if stderr:
            print(stderr, file=sys.stderr, flush=True)
            if err_re.search(stderr):
                failed = True
        if query_err_re.search(stdout):
            print(stdout, file=sys.stderr, end="", flush=True)
            failed = True
            continue
        if rc < 0:
            sig = -rc
            try:
                sig_name = signal.Signals(sig).name
            except ValueError:
                sig_name = f"SIG{sig}"
            print(
                f"Error: clang-query killed by {sig_name} (signal {sig}) on {rel}.",
                file=sys.stderr,
                flush=True,
            )
            failed = True
            continue
        if rc != 0:
            print(f"Error: clang-query exited {rc} on {rel}.", file=sys.stderr, flush=True)
            failed = True
        count = len(match_re.findall(stdout))
        if count:
            matches += count
            print(stdout.replace(prefix, ""), end="", flush=True)
        if total > 20 and done % 50 == 0 and done < total:
            print(f"Checked {done}/{total} files...", flush=True)

if failed:
    sys.exit(2)
if matches:
    print(
        f"❌ Found {matches} integer arithmetic expression(s) widened to floating point "
        f"(widen operands before *, +, or -).",
        file=sys.stderr,
    )
    sys.exit(1)
print(f"✅ No integer arithmetic widened to floating point (checked {total} file(s)).")
PY
