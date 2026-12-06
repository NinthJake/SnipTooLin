#!/bin/sh
# Smoke-checks the OCR fixtures against a built snip binary.
# usage: testdata/ocr/verify.sh [path-to-snip]
set -eu

snip=${1:-./build/snip}
dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
status=0

for png in "$dir"/*.png; do
    expected=${png%.png}.expected.txt
    if ! "$snip" --ocr "$png" | diff -u "$expected" -; then
        echo "FAIL: $(basename "$png")" >&2
        status=1
    fi
done

# A crop returns only the line inside it.
region=$("$snip" --ocr "$dir/ui-light.png" --ocr-region 30,90,840,60)
if [ "$region" != "Every snip is saved to the pictures folder." ]; then
    echo "FAIL: --ocr-region returned '$region'" >&2
    status=1
fi

# Boxes are inside the crop and one line per word.
boxes=$("$snip" --ocr "$dir/screenshot-block.png" --ocr-region 20,30,720,70 --ocr-boxes)
count=$(printf '%s\n' "$boxes" | wc -l)
if [ "$count" -ne 5 ]; then
    echo "FAIL: expected 5 boxes, got $count" >&2
    status=1
fi
if ! printf '%s\n' "$boxes" | awk -F'\t' '
    $1 < 19 || $2 < 29 || $1 + $3 > 741 || $2 + $4 > 101 { exit 1 }
    NF < 6 { exit 1 }'; then
    echo "FAIL: a box lies outside the requested region" >&2
    status=1
fi

# Bad input exits 2 for arguments, 4 for an unreadable image.
"$snip" --ocr "$dir/ui-light.png" --ocr-region 1,2,3 >/dev/null 2>&1 && status=1
[ $? -eq 2 ] || { echo "FAIL: bad --ocr-region did not exit 2" >&2; status=1; }
"$snip" --ocr "$dir/does-not-exist.png" >/dev/null 2>&1 && status=1
[ $? -eq 4 ] || { echo "FAIL: unreadable image did not exit 4" >&2; status=1; }

if [ "$status" -eq 0 ]; then
    echo "OCR fixtures OK"
fi
exit "$status"
