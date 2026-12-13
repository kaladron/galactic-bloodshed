#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
#
# Audit potentially dead (unreferenced) symbols linked into GB executables.
# Uses lld's --print-gc-sections output when available (requires a build
# configured with -ffunction-sections -fdata-sections -Wl,--gc-sections).
#
# Usage:
#   ./tools/check-dead-code.sh [build_dir] [target]
# Defaults: build_dir=build, target=GB

set -euo pipefail

BUILD_DIR="${1:-build}"
TARGET="${2:-GB}"

if [[ ! -d "${BUILD_DIR}" ]]; then
  echo "Error: build directory '${BUILD_DIR}' not found." >&2
  exit 1
fi

NINJA_CMD=$(ninja -C "${BUILD_DIR}" -t commands "gb/${TARGET}" | tail -n 1)
if [[ -z "${NINJA_CMD}" ]]; then
  echo "Error: could not resolve link command for target 'gb/${TARGET}'." >&2
  exit 1
fi

# Re-run the link step into a temporary output with --print-gc-sections
TMP_OUT=$(mktemp)
trap 'rm -f "${TMP_OUT}"' EXIT

GC_CMD=$(printf '%s\n' "${NINJA_CMD}" | sed "s|-o gb/${TARGET}|-o ${TMP_OUT} -Wl,--print-gc-sections|")
echo "Auditing GC'd sections for target 'gb/${TARGET}'..."
(cd "${BUILD_DIR}" && bash -c "${GC_CMD}" 2>&1) \
  | grep "removing unused section" \
  | grep -E "\.text\._Z(N)?(2GB|13EntityManager|6Sector|6Planet|4Ship|4Star|4Race)" \
  | sed 's/.*removing unused section .*: //' \
  | sort -u \
  | head -n 100
