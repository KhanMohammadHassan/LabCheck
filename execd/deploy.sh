#!/usr/bin/env bash
# Deploy labcheck-execd + the Stage-1 sandbox image on labcheck-server.
#
# Run as root from the repository checkout:
#   sudo bash execd/deploy.sh
#
# Idempotent: rebuilds the sandbox image from the current sources, installs
# the broker to /opt/labcheck-execd (backing up any previous unit file),
# and (re)starts the service. Rollback: see execd/README.md.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
INSTALL_DIR="/opt/labcheck-execd"
UNIT_SRC="${REPO_ROOT}/execd/systemd/labcheck-execd.service"
UNIT_DST="/etc/systemd/system/labcheck-execd.service"
IMAGE="labcheck-sandbox:local"

if [[ "$(id -u)" -ne 0 ]]; then
    echo "deploy.sh must run as root (docker + systemd access required)" >&2
    exit 1
fi

echo "==> Building sandbox image ${IMAGE} from ${REPO_ROOT}"
docker build -f "${REPO_ROOT}/execd/Dockerfile.sandbox" -t "${IMAGE}" "${REPO_ROOT}"

echo "==> Installing broker to ${INSTALL_DIR}"
install -d -m 0755 "${INSTALL_DIR}"
install -m 0644 "${REPO_ROOT}/execd/labcheck_execd.py" "${INSTALL_DIR}/labcheck_execd.py"
install -m 0644 "${REPO_ROOT}/execd/README.md" "${INSTALL_DIR}/README.md"

echo "==> Installing systemd unit ${UNIT_DST}"
if [[ -f "${UNIT_DST}" ]]; then
    cp -a "${UNIT_DST}" "${UNIT_DST}.bak-$(date +%Y%m%d%H%M%S)"
fi
install -m 0644 "${UNIT_SRC}" "${UNIT_DST}"

echo "==> Reloading systemd and (re)starting labcheck-execd"
systemctl daemon-reload
systemctl enable labcheck-execd.service
systemctl restart labcheck-execd.service
sleep 2
systemctl is-active labcheck-execd.service
ls -la /run/labcheck-execd/ /run/labcheck-jobs/ 2>/dev/null || true

echo "==> Deploy complete. Portal execution stays disabled until LABCHECK_EXEC_MODE=execd is set on the portal."
