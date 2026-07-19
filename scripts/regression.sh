#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
FORGEJO_IMAGE=${FORGEJO_IMAGE:-codeberg.org/forgejo/forgejo:15}
COMPAT_IMAGE=${COMPAT_IMAGE:-local/forgejo:getrandom-compat-test}
PROFILE="$ROOT/seccomp-no-getrandom.json"

printf '%s\n' "Building compatibility image from $FORGEJO_IMAGE"
docker build --pull \
  --build-arg "FORGEJO_IMAGE=$FORGEJO_IMAGE" \
  -f "$ROOT/Dockerfile.forgejo" \
  -t "$COMPAT_IMAGE" "$ROOT"

set +e
docker run --rm \
  --security-opt "seccomp=$PROFILE" \
  --entrypoint /bin/sh "$FORGEJO_IMAGE" \
  -c 'git init -q /tmp/t && git -C /tmp/t update-server-info' >/tmp/forgejo-stock-test.log 2>&1
stock_status=$?
set -e

if [ "$stock_status" -eq 0 ]; then
  echo "stock Forgejo unexpectedly passed; upstream may no longer need the shim"
  cat /tmp/forgejo-stock-test.log
  exit 1
fi
echo "stock Forgejo: expected failure observed"

docker run --rm \
  --security-opt "seccomp=$PROFILE" \
  --entrypoint /bin/sh "$COMPAT_IMAGE" \
  -c 'git init -q /tmp/t && git -C /tmp/t update-server-info && echo PASS'

echo "compatibility image: PASS"
