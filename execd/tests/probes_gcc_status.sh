#!/usr/bin/env bash
# Evidence probe (Gate D2/F3): record the GCC child's identity/caps as
# actually executed by the worker inside the sandbox. Builds a temporary
# image with a `gcc` shim first in /usr/local/bin (which precedes
# /usr/bin in the worker's allowlisted PATH); the shim dumps
# /proc/self/status + id to a bind-mounted output dir, then execs the
# real GCC. Run as root on labcheck-server:
#   sudo bash execd/tests/probes_gcc_status.sh
set -euo pipefail

WORK="$(mktemp -d /tmp/gcc-status.XXXXXX)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/shim" "$WORK/out" "$WORK/job" "$WORK/buildctx"
chmod 0777 "$WORK/out"  # shim runs as compiler uid 10002 and must write here

cat > "$WORK/shim/gcc" <<'SHIM'
#!/bin/sh
{
  echo "--- gcc shim ---"
  id
  grep -E '^(Uid|Gid|Groups|CapInh|CapPrm|CapEff|CapBnd|CapAmb|NoNewPrivs|Seccomp):' /proc/self/status
} > /out/gcc_status.txt 2>&1
exec /usr/bin/gcc "$@"
SHIM
chmod +x "$WORK/shim/gcc"

cat > "$WORK/job/solution.c" <<'EOF'
#include <stdio.h>
int main(void) { printf("hi\n"); return 0; }
EOF
printf '' > "$WORK/job/stdin.txt"

cat > "$WORK/buildctx/Dockerfile" <<'EOF'
FROM labcheck-sandbox:local
COPY gcc /usr/local/bin/gcc
EOF
cp "$WORK/shim/gcc" "$WORK/buildctx/gcc"
docker build -q -t labcheck-sandbox-gccprobe:local "$WORK/buildctx" >/dev/null

docker run --rm --init --runtime=runsc --network none --read-only \
  --cap-drop=ALL --cap-add=CAP_CHOWN --cap-add=CAP_SETUID --cap-add=CAP_SETGID \
  --cap-add=CAP_DAC_OVERRIDE --cap-add=CAP_KILL \
  --security-opt=no-new-privileges --pids-limit=512 \
  --memory=512m --memory-swap=512m --cpus=1 \
  --ulimit core=0 --ulimit nofile=1024 \
  --tmpfs /work:rw,exec,size=128m,nr_inodes=16k,mode=0755 \
  --tmpfs /tmp:rw,size=32m,nr_inodes=4k,mode=0700 \
  --tmpfs /dev/shm:ro,noexec,nosuid,nodev,size=1m \
  --mount "type=bind,src=$WORK/job,dst=/job,readonly" \
  --mount "type=bind,src=$WORK/out,dst=/out" \
  labcheck-sandbox-gccprobe:local \
  /usr/local/bin/labcheck_eval_worker --mode sandbox-run \
  --source /job/solution.c --binary /work/solution.bin --work-root /work \
  --run-as-uid 10001 --run-as-gid 10001 \
  --compiler-uid 10002 --compiler-gid 10002 \
  --stdin /job/stdin.txt --timeout-ms 1000 --mem-mb 256 \
  --output-limit 65536 --max-fds 64 >/dev/null

echo "=== gcc child status (recorded by shim) ==="
cat "$WORK/out/gcc_status.txt"
docker rmi labcheck-sandbox-gccprobe:local >/dev/null || true
echo "GCC_STATUS_PROBE_DONE"
