#!/usr/bin/env bash
# M15-A deterministic private deployment of the LabCheck portal.
#
# Run as root ON THE SERVER from the repo checkout:
#   sudo bash portal/deploy.sh [repo_root]
# Rollback:
#   sudo bash portal/deploy.sh --rollback
#
# Layout (Gemini guardrails + ChatGPT safeguards, merged):
#   /opt/labcheck-portal/releases/<commit>/   code+data (root:labcheck-web, read-only)
#   /opt/labcheck-portal/current -> releases/<commit>
#   /var/lib/labcheck-portal/labcheck.db     writable state (labcheck-web)
#   /etc/labcheck/portal.env                 secrets/env (0640 root:labcheck-web)
#   /opt/labcheck-portal.backup-<ts>         preserved pre-deploy skeleton
#   /opt/labcheck-portal.skeleton-<ts>       skeleton moved aside at cutover
#
# Safety invariants: execution stays DISABLED (DB kill-switch seeded false),
# LABCHECK_EXEC_MODE=execd locked in env file, no tunnel/public exposure,
# skeleton preserved for instant rollback. Idempotent-ish: re-running with
# a new commit cuts over to the new release; existing DB/env/admin are kept.
set -euo pipefail

REPO="${1:-/home/labadmin/LabCheck}"
if [[ "${1:-}" == "--rollback" ]]; then
    MODE=rollback
    REPO=/home/labadmin/LabCheck
else
    MODE=deploy
fi
TS="$(date +%Y%m%d%H%M%S)"
PORTAL_HOME=/opt/labcheck-portal
STATE_DIR=/var/lib/labcheck-portal
ENV_FILE=/etc/labcheck/portal.env
UNIT_DST=/etc/systemd/system/labcheck-portal.service
ADMIN_PW_FILE=/root/labcheck-portal-admin.password

log() { echo "[deploy] $*"; }

rollback() {
    log "rolling back to preserved skeleton"
    systemctl stop labcheck-portal.service || true
    # Restore skeleton contents (moved aside at cutover) if present.
    local skel
    skel="$(ls -dt /opt/labcheck-portal.skeleton-* 2>/dev/null | head -1 || true)"
    if [[ -n "$skel" && -d "$skel" ]]; then
        for item in app static venv .cache; do
            if [[ -e "$skel/$item" ]]; then
                rm -rf "$PORTAL_HOME/$item"
                mv "$skel/$item" "$PORTAL_HOME/$item"
            fi
        done
        rm -f "$PORTAL_HOME/current"
        log "skeleton restored from $skel"
    else
        log "no skeleton backup found; leaving release in place (service stopped)"
    fi
    local unit_bak
    unit_bak="$(ls -t /etc/systemd/system/labcheck-portal.service.bak-* 2>/dev/null | head -1 || true)"
    if [[ -n "$unit_bak" ]]; then
        cp -a "$unit_bak" "$UNIT_DST"
        log "unit restored from $unit_bak"
    fi
    systemctl daemon-reload
    systemctl restart labcheck-portal.service
    sleep 2
    curl -fsS http://127.0.0.1/api/health || true
    echo
    log "rollback complete"
}

if [[ "$MODE" == "rollback" ]]; then
    rollback
    exit 0
fi

if [[ "$(id -u)" -ne 0 ]]; then
    echo "deploy.sh must run as root" >&2
    exit 1
fi
COMMIT="$(cd "$REPO" && git rev-parse --short HEAD)"
REL="$PORTAL_HOME/releases/$COMMIT"
log "deploying commit $COMMIT from $REPO"

# 0) Fresh trusted worker binary (built as labadmin, never as root in repo).
sudo -u labadmin make -C "$REPO" eval-worker >/dev/null
log "eval worker built"

# 1) Preserve skeleton + old unit (once, before first cutover).
if [[ -f "$PORTAL_HOME/app/main.py" ]]; then
    if [[ ! -e "/opt/labcheck-portal.backup-$TS" ]]; then
        cp -a "$PORTAL_HOME" "/opt/labcheck-portal.backup-$TS"
        log "skeleton backed up to /opt/labcheck-portal.backup-$TS"
    fi
fi
if [[ -f "$UNIT_DST" ]] && ! grep -q "releases/" "$UNIT_DST" 2>/dev/null; then
    cp -a "$UNIT_DST" "$UNIT_DST.bak-$TS"
    log "old unit backed up to $UNIT_DST.bak-$TS"
fi

# 2) Stage the release tree.
mkdir -p "$REL/portal" "$REL/data" "$REL/build" "$STATE_DIR" /etc/labcheck
rm -rf "$REL/portal/app" "$REL/portal/.venv"
cp -a "$REPO/portal/app" "$REPO/portal/requirements.txt" "$REPO/portal/backup.py" "$REPO/portal/e2e" "$REL/portal/"
# Regenerate the venv in-place (a copied venv's shebangs point back at the
# repo path under /home/labadmin, which labcheck-web cannot traverse).
chown labcheck-web:labcheck-web "$REL/portal"
sudo -u labcheck-web /usr/bin/python3 -m venv "$REL/portal/.venv"
sudo -u labcheck-web "$REL/portal/.venv/bin/pip" install -q -r "$REL/portal/requirements.txt"
log "venv created in release"
cp -a "$REPO/data/challenges" "$REL/data/challenges"
install -m 0555 "$REPO/build/labcheck_eval_worker" "$REL/build/labcheck_eval_worker"
printf "commit=%s\ndeployed_utc=%s\nrepo=%s\n" "$COMMIT" "$(date -u +%FT%TZ)" "$REPO" > "$REL/RELEASE.txt"

# Ownership/permissions: code+data read-only for labcheck-web, venv owned by it.
chown -R root:labcheck-web "$REL/portal/app" "$REL/portal/e2e" "$REL/data" "$REL/build"
find "$REL/portal/app" "$REL/portal/e2e" "$REL/data" -type d -exec chmod 0750 {} +
find "$REL/portal/app" "$REL/portal/e2e" "$REL/data" -type f -exec chmod 0640 {} +
chmod 0755 "$REL/build/labcheck_eval_worker"
# (venv already owned by labcheck-web from creation)
chown labcheck-web:labcheck-web "$STATE_DIR"
chmod 0750 "$STATE_DIR"
log "release staged at $REL"

# 3) Environment file (create once; preserve on redeploy).
if [[ ! -f "$ENV_FILE" ]]; then
    cat > "$ENV_FILE" <<EOF
LABCHECK_DB_PATH=$STATE_DIR/labcheck.db
LABCHECK_EXEC_MODE=execd
LABCHECK_COOKIE_SECURE=false
LABCHECK_CHALLENGES_DIR=$PORTAL_HOME/current/data/challenges
LABCHECK_WORKER_BIN=$PORTAL_HOME/current/build/labcheck_eval_worker
LABCHECK_REPO_ROOT=$PORTAL_HOME/current
PYTHONDONTWRITEBYTECODE=1
EOF
    chown root:labcheck-web "$ENV_FILE"
    chmod 0640 "$ENV_FILE"
    log "wrote $ENV_FILE"
fi

# 4) Fresh production DB (never copy dev/test DBs) + kill-switch OFF + admin.
DB="$STATE_DIR/labcheck.db"
if [[ ! -f "$DB" ]]; then
    log "initializing production DB at $DB"
    sudo -u labcheck-web env LABCHECK_DB_PATH="$DB" LABCHECK_EXEC_MODE=execd \
        "$REL/portal/.venv/bin/python3.14" -c "
import sys; sys.path.insert(0, '$REL/portal')
from app.config import load_settings
from app.db import init_db, connect_db
s = load_settings(); init_db(s.db_path)
c = connect_db(s.db_path)
c.execute(\"INSERT INTO system_settings(key,value,updated_at) VALUES('execution_enabled','false',datetime('now')) ON CONFLICT(key) DO UPDATE SET value='false'\")
c.commit(); c.close()
print('db ready, execution_enabled=false')
"
    if [[ ! -f "$ADMIN_PW_FILE" ]]; then
        openssl rand -base64 18 > "$ADMIN_PW_FILE"
        chmod 0600 "$ADMIN_PW_FILE"
        log "generated staging admin password at $ADMIN_PW_FILE (root-only)"
    fi
    PW="$(cat "$ADMIN_PW_FILE")"
    printf '%s\n' "$PW" | sudo -u labcheck-web env LABCHECK_DB_PATH="$DB" LABCHECK_EXEC_MODE=execd \
        "$REL/portal/.venv/bin/python3.14" -c "
import sys; sys.path.insert(0, '$REL/portal')
sys.argv = ['cli', 'create-admin', '--username', 'admin', '--display-name', 'LabCheck Admin']
from app.cli import main; main()
" || true
    log "admin bootstrap attempted (see $ADMIN_PW_FILE for the generated password)"
else
    log "existing production DB preserved at $DB"
fi

# 5) Cutover: move skeleton aside (preserved), point current at release.
if [[ -f "$PORTAL_HOME/app/main.py" ]]; then
    SKEL="/opt/labcheck-portal.skeleton-$TS"
    mkdir -p "$SKEL"
    for item in app static venv .cache; do
        if [[ -e "$PORTAL_HOME/$item" ]]; then
            mv "$PORTAL_HOME/$item" "$SKEL/$item"
        fi
    done
    log "skeleton moved to $SKEL"
fi
ln -sfn "releases/$COMMIT" "$PORTAL_HOME/current"
log "current -> releases/$COMMIT"

# 6) Hardened systemd unit (workers pinned to 1: in-process limiter/locks).
cat > "$UNIT_DST" <<'EOF'
[Unit]
Description=LabCheck Portal API (M15 release)
After=network.target labcheck-execd.service
Wants=labcheck-execd.service

[Service]
Type=simple
User=labcheck-web
Group=labcheck-web
WorkingDirectory=/opt/labcheck-portal/current/portal
EnvironmentFile=/etc/labcheck/portal.env
Environment=PYTHONUNBUFFERED=1
ExecStart=/opt/labcheck-portal/current/portal/.venv/bin/uvicorn app.main:app --host 127.0.0.1 --port 8000 --workers 1
Restart=on-failure
RestartSec=3
TimeoutStopSec=20
UMask=0027
NoNewPrivileges=yes
PrivateTmp=yes
ProtectSystem=strict
ProtectHome=yes
ProtectKernelTunables=yes
ProtectKernelModules=yes
ProtectControlGroups=yes
RestrictSUIDSGID=yes
ReadWritePaths=/var/lib/labcheck-portal

[Install]
WantedBy=multi-user.target
EOF
chmod 0644 "$UNIT_DST"

systemctl daemon-reload
systemctl restart labcheck-portal.service
sleep 3
systemctl is-active labcheck-portal.service
curl -fsS http://127.0.0.1/api/health
echo
log "deploy complete: commit $COMMIT live (execution disabled in DB until staging verification)"
