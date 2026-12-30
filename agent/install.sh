#!/usr/bin/env bash
# Installa / aggiorna CardOS agent su Debian.
#   sudo ./install.sh [utente]
# - la config esistente in /opt/cardos-agent/config.yaml viene MANTENUTA;
#   le sezioni nuove del template che mancano vengono aggiunte in fondo
# - rigenera sudoers e gli script dei comandi root
set -euo pipefail
USER_NAME="${1:-${SUDO_USER:?uso: sudo ./install.sh <utente>}}"
DEST=/opt/cardos-agent
HERE="$(cd "$(dirname "$0")" && pwd)"

install -d -m 755 "$DEST"
install -m 644 "$HERE/cardputer_agent.py" "$DEST/"

if [ ! -d "$DEST/venv" ]; then
  python3 -m venv "$DEST/venv"
  "$DEST/venv/bin/pip" install -q fastapi uvicorn pyyaml
fi
PY="$DEST/venv/bin/python"

if [ ! -f "$DEST/config.yaml" ]; then
  install -m 640 -o root -g "$USER_NAME" "$HERE/config.yaml" "$DEST/config.yaml"
else
  # aggiunge le sezioni top-level mancanti (preserva commenti e valori esistenti)
  "$PY" - "$DEST/config.yaml" "$HERE/config.yaml" <<'PY'
import re, sys, yaml
cur_path, tpl_path = sys.argv[1], sys.argv[2]
cur = yaml.safe_load(open(cur_path)) or {}
tpl_text = open(tpl_path).read()
blocks, key, buf = {}, None, []
for line in tpl_text.splitlines(keepends=True):
    m = re.match(r"^([A-Za-z_]+):", line)
    if m:
        if key: blocks[key] = "".join(buf)
        key, buf = m.group(1), [line]
    elif key:
        buf.append(line)
if key: blocks[key] = "".join(buf)
missing = [k for k in blocks if k not in cur]
if missing:
    with open(cur_path, "a") as f:
        f.write("\n# --- sezioni aggiunte da install.sh ---\n")
        for k in missing: f.write(blocks[k].rstrip() + "\n\n")
    print(">> Sezioni aggiunte alla config:", ", ".join(missing))
PY
  chown root:"$USER_NAME" "$DEST/config.yaml"; chmod 640 "$DEST/config.yaml"
fi

# token casuale se non impostato
if grep -q 'CAMBIA-' "$DEST/config.yaml"; then
  TOK=$(openssl rand -hex 16)
  sed -i "s/CAMBIA-con-openssl-rand-hex-16/$TOK/" "$DEST/config.yaml"
  echo ">> Token generato: $TOK   (copialo nel config.json del Cardputer)"
fi

# script per i comandi root + sudoers
rm -rf "$DEST/cmds"; install -d -m 755 -o root -g root "$DEST/cmds"
SUDOERS_TMP=$(mktemp)
"$PY" - "$DEST/config.yaml" "$DEST/cmds" "$USER_NAME" "$SUDOERS_TMP" <<'PY'
import os, re, sys, yaml
cfg_path, cmd_dir, user, sudoers = sys.argv[1:5]
c = yaml.safe_load(open(cfg_path)) or {}
lines = []
for u in ((c.get("services") or {}).get("systemd") or []):
    for a in ("start", "stop", "restart"):
        lines.append(f"{user} ALL=(root) NOPASSWD: /usr/bin/systemctl {a} {u}")
for cmd in (c.get("commands") or []):
    if not cmd.get("root"):
        continue
    cid = str(cmd.get("id", ""))
    if not re.fullmatch(r"[A-Za-z0-9_-]+", cid):
        print(f"!! id comando non valido: {cid!r}, saltato"); continue
    path = os.path.join(cmd_dir, f"{cid}.sh")
    with open(path, "w") as f:
        f.write("#!/bin/bash\nset -o pipefail\nexport DEBIAN_FRONTEND=noninteractive\n" + str(cmd.get("cmd", "true")) + "\n")
    os.chmod(path, 0o755)
    lines.append(f"{user} ALL=(root) NOPASSWD: {path}")
open(sudoers, "w").write("\n".join(lines) + "\n")
PY
visudo -cf "$SUDOERS_TMP" >/dev/null && install -m 440 "$SUDOERS_TMP" /etc/sudoers.d/cardos-agent
rm -f "$SUDOERS_TMP"

sed "s/^User=.*/User=$USER_NAME/; s/^Group=.*/Group=$USER_NAME/" "$HERE/cardos-agent.service" > /etc/systemd/system/cardos-agent.service
systemctl daemon-reload
systemctl enable cardos-agent >/dev/null 2>&1
systemctl restart cardos-agent
sleep 3
systemctl --no-pager status cardos-agent | head -5
echo ">> Fatto. Test: curl -H \"X-Token: \$TOKEN\" http://localhost:8765/api/alerts"
