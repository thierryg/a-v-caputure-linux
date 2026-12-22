#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Updates resources/i18n/*.ts from the sources; new texts are marked "unfinished".
# Edit them with Qt Linguist, then run the build: it compiles and embeds the .qm files.
set -euo pipefail
cd "$(dirname "$0")/.."
sysroot=${LCS_SYSROOT:-}
lupdate=
for candidate in "$sysroot"/usr/lib/qt6/bin/lupdate /usr/lib/qt6/bin/lupdate /usr/lib64/qt6/bin/lupdate \
    "$(command -v lupdate6 || true)" "$(command -v lupdate-qt6 || true)"; do
    [[ -x $candidate ]] && { lupdate=$candidate; break; }
done
[[ -n $lupdate ]] || { echo "error: lupdate of Qt 6 was not found; run 'make deps'" >&2; exit 1; }
[[ -n $sysroot ]] && LD_LIBRARY_PATH=$(echo "$sysroot"/usr/lib/*-linux-gnu) && export LD_LIBRARY_PATH
for language in fr es de nl pt it; do
    "$lupdate" -silent -locations none -no-obsolete src -ts "resources/i18n/lcs_$language.ts"
done
if grep -l 'type="unfinished"' resources/i18n/*.ts; then
    echo "The files above contain texts that need a translation."
fi
