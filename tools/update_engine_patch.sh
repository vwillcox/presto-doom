#!/bin/sh
# Save edits made in build/engine-presto back into patches/presto-demo.patch.
set -eu
cd "$(dirname "$0")/.."
git -C build/engine-presto diff HEAD --no-ext-diff --no-color --diff-algorithm=myers \
    --src-prefix=a/ --dst-prefix=b/ > patches/presto-demo.patch
echo "Updated patches/presto-demo.patch"
