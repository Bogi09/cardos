#!/usr/bin/env python3
"""CardOS agent — API per controllare l'home server dal Cardputer.

Tutti gli endpoint richiedono l'header  X-Token: <token>

  GET  /api/ping
  GET  /api/system
  GET  /api/alerts
  GET  /api/govee                     GET /api/govee/history?name=&limit=
  GET  /api/meross                    GET /api/meross/history?name=&limit=
  GET  /api/speedtest                 GET /api/speedtest/history?limit=
  GET  /api/services                  POST /api/services/{kind}/{name}/{action}
  GET  /api/services/{kind}/{name}/logs?n=
  GET  /api/docker                    (stats CPU/RAM di tutti i container)
  GET  /api/pihole                    POST /api/pihole/disable?seconds=  POST /api/pihole/enable
  GET  /api/ha                        POST /api/ha/{entity_id}/toggle
  GET  /api/commands                  POST /api/commands/{id}   GET /api/jobs/{job_id}
  GET  /api/hosts                     (ping degli host Wake-on-LAN)

Avvio:  CARDOS_CONFIG=/opt/cardos-agent/config.yaml python3 cardputer_agent.py
"""
from __future__ import annotations

import json
import os
import secrets
import shutil
import socket
import sqlite3
import subprocess
import threading
import time
import urllib.error
import urllib.request
from collections import deque
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
from datetime import datetime, timezone
from pathlib import Path

import yaml
from fastapi import Depends, FastAPI, Header, HTTPException, Query

CONFIG_PATH = os.environ.get("CARDOS_CONFIG", str(Path(__file__).with_name("config.yaml")))
with open(CONFIG_PATH, encoding="utf-8") as f:
    CFG = yaml.safe_load(f) or {}

TOKEN: str = str(CFG.get("token", ""))
if not TOKEN or TOKEN.startswith("CAMBIA"):
    raise SystemExit("Imposta un token vero in config.yaml (es. `openssl rand -hex 16`)")


def section(name: str) -> dict:
    return CFG.get(name) or {}


GOVEE = section("govee")
MEROSS = section("meross")
SPEEDTEST = section("speedtest")
PIHOLE = section("pihole")
HA = section("homeassistant")
ALERTS = section("alerts")
SERVICES = section("services")
SYSTEMD_UNITS: list[str] = list(SERVICES.get("systemd") or [])
DOCKER_NAMES: list[str] = list(SERVICES.get("docker") or [])
DOCKER_ALL: bool = bool(SERVICES.get("docker_all", False))
DOCKER_ANY_ACTION: bool = bool(SERVICES.get("docker_any_action", True))
ALLOW_ACTIONS: bool = bool(SERVICES.get("allow_actions", True))
DISKS: list[str] = list(section("system").get("disks", ["/"]))
COMMANDS: list[dict] = list(CFG.get("commands") or [])
WOL_HOSTS: list[dict] = list(CFG.get("hosts") or [])
CMD_DIR = Path(CONFIG_PATH).parent / "cmds"
USE_SUDO = os.geteuid() != 0
ACTIONS = {"start", "stop", "restart"}
MAX_LINE = 160

app = FastAPI(title="CardOS agent", docs_url=None, redoc_url=None)


def auth(x_token: str = Header(default="")) -> None:
    if not secrets.compare_digest(x_token, TOKEN):
        raise HTTPException(status_code=401, detail="bad token")


def run(cmd: list[str], timeout: float = 15) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)


def _ts(v) -> str:
    """ISO (anche UTC con microsecondi) o epoch -> 'gg/mm HH:MM' ora locale."""
    if v is None:
        return ""
    try:
        if isinstance(v, (int, float)) or str(v).replace(".", "", 1).isdigit():
            f = float(v)
            return datetime.fromtimestamp(f / 1000 if f > 1e11 else f).strftime("%d/%m %H:%M")
        d = datetime.fromisoformat(str(v).replace("Z", "+00:00"))
        if d.tzinfo:
            d = d.astimezone()
        return d.strftime("%d/%m %H:%M")
    except (ValueError, OverflowError, OSError):
        return str(v)


def _num(v, nd: int = 1):
    try:
        return round(float(v), nd)
    except (TypeError, ValueError):
        return None


def open_db(cfg: dict, label: str) -> sqlite3.Connection:
    db = cfg.get("db")
    if not db or not Path(db).exists():
        raise HTTPException(503, f"DB {label} non trovato: {db}")
    con = sqlite3.connect(f"file:{db}?mode=ro", uri=True, timeout=5)
    con.row_factory = sqlite3.Row
    return con


def query(cfg: dict, label: str, key: str, params: dict | None = None) -> list[sqlite3.Row]:
    if not cfg.get(key):
        raise HTTPException(503, f"{label}: '{key}' non configurata")
    with closing(open_db(cfg, label)) as con:
        return con.execute(cfg[key], params or {}).fetchall()


def col(row: sqlite3.Row, name: str, default=None):
    return row[name] if name in row.keys() else default


# ---------------------------------------------------------------- system
def _cpu_times() -> tuple[int, int]:
    with open("/proc/stat") as f:
        vals = [int(x) for x in f.readline().split()[1:]]
    idle = vals[3] + (vals[4] if len(vals) > 4 else 0)
    return idle, sum(vals)


def cpu_percent(interval: float = 0.25) -> float:
    i1, t1 = _cpu_times()
    time.sleep(interval)
    i2, t2 = _cpu_times()
    dt = t2 - t1
    return round(100.0 * (1 - (i2 - i1) / dt), 1) if dt else 0.0


def cpu_temp() -> float | None:
    """Preferisce coretemp/k10temp/x86_pkg_temp, poi la thermal zone più calda."""
    hw = Path("/sys/class/hwmon")
    if hw.exists():
        for d in sorted(hw.iterdir()):
            try:
                name = (d / "name").read_text().strip()
            except OSError:
                continue
            if name in ("coretemp", "k10temp", "zenpower", "cpu_thermal"):
                inp = d / "temp1_input"
                if inp.exists():
                    return round(int(inp.read_text()) / 1000, 1)
    best = None
    for z in Path("/sys/class/thermal").glob("thermal_zone*"):
        try:
            t = int((z / "temp").read_text()) / 1000
            if (z / "type").read_text().strip() == "x86_pkg_temp":
                return round(t, 1)
            best = t if best is None else max(best, t)
        except (OSError, ValueError):
            pass
    return round(best, 1) if best is not None else None


def meminfo() -> dict:
    m = {}
    with open("/proc/meminfo") as f:
        for line in f:
            k, v = line.split(":", 1)
            m[k] = int(v.split()[0]) * 1024
    total = m.get("MemTotal", 0)
    avail = m.get("MemAvailable", m.get("MemFree", 0))
    return {"used": total - avail, "total": total}


def local_ip() -> str:
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.connect(("10.255.255.255", 1))
            return s.getsockname()[0]
    except OSError:
        return "?"


def disks() -> list[dict]:
    out = []
    for mnt in DISKS:
        try:
            du = shutil.disk_usage(mnt)
            out.append({"mount": mnt, "used": du.used, "total": du.total})
        except OSError:
            pass
    return out


@app.get("/api/ping", dependencies=[Depends(auth)])
def ping():
    return {"ok": True, "host": socket.gethostname(), "time": int(time.time())}


@app.get("/api/system", dependencies=[Depends(auth)])
def system():
    with open("/proc/uptime") as f:
        uptime = int(float(f.read().split()[0]))
    return {
        "host": socket.gethostname(),
        "ip": local_ip(),
        "uptime": uptime,
        "load": [round(x, 2) for x in os.getloadavg()],
        "cpu_pct": cpu_percent(),
        "cpu_temp": cpu_temp(),
        "mem": meminfo(),
        "disks": disks(),
    }


# ---------------------------------------------------------------- govee
@app.get("/api/govee", dependencies=[Depends(auth)])
def govee_latest():
    rows = query(GOVEE, "Govee", "latest_query")
    return {
        "sensors": [
            {"name": str(r["name"]), "temp": _num(r["temp"]), "hum": _num(r["hum"]), "ts": _ts(r["ts"])}
            for r in rows
        ]
    }


@app.get("/api/govee/history", dependencies=[Depends(auth)])
def govee_history(name: str, limit: int = Query(60, ge=2, le=240)):
    rows = list(reversed(query(GOVEE, "Govee", "history_query", {"name": name, "limit": limit})))
    return {
        "name": name,
        "first_ts": _ts(rows[0]["ts"]) if rows else "",
        "last_ts": _ts(rows[-1]["ts"]) if rows else "",
        "temp": [_num(r["temp"]) for r in rows],
        "hum": [_num(r["hum"]) for r in rows],
    }


# ---------------------------------------------------------------- meross
def _parse_dt(v) -> datetime | None:
    try:
        d = datetime.fromisoformat(str(v).replace("Z", "+00:00"))
        return d if d.tzinfo else d.astimezone()
    except ValueError:
        return None


def meross_today_kwh() -> dict:
    """Integra la potenza da mezzanotte locale (trapezi, salta buchi > 15 min)."""
    midnight = datetime.now().astimezone().replace(hour=0, minute=0, second=0, microsecond=0)
    since = midnight.astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%S+00:00")
    acc: dict[str, float] = {}
    prev: dict[str, tuple[datetime, float]] = {}
    for r in query(MEROSS, "Meross", "today_rows_query", {"since": since}):
        name, t, p = str(r["name"]), _parse_dt(r["ts"]), r["power"]
        if t is None or p is None:
            continue
        if name in prev:
            t0, p0 = prev[name]
            dt_h = (t - t0).total_seconds() / 3600
            if 0 < dt_h <= 0.25:
                acc[name] = acc.get(name, 0.0) + (p0 + p) / 2 * dt_h / 1000
        acc.setdefault(name, 0.0)
        prev[name] = (t, float(p))
    return {k: round(v, 3) for k, v in acc.items()}


@app.get("/api/meross", dependencies=[Depends(auth)])
def meross_latest():
    """latest_query -> name, power [W], (opz.) today [kWh], (opz.) voltage, ts"""
    rows = query(MEROSS, "Meross", "latest_query")
    today = meross_today_kwh() if MEROSS.get("today_rows_query") else {}
    return {
        "plugs": [
            {
                "name": str(r["name"]),
                "power": _num(r["power"]),
                "today": today.get(str(r["name"]), _num(col(r, "today"), 2)),
                "voltage": _num(col(r, "voltage")),
                "on": None if col(r, "is_on") is None else bool(col(r, "is_on")),
                "ts": _ts(r["ts"]),
            }
            for r in rows
        ]
    }


@app.get("/api/meross/history", dependencies=[Depends(auth)])
def meross_history(name: str, limit: int = Query(60, ge=2, le=240)):
    rows = list(reversed(query(MEROSS, "Meross", "history_query", {"name": name, "limit": limit})))
    return {
        "name": name,
        "first_ts": _ts(rows[0]["ts"]) if rows else "",
        "last_ts": _ts(rows[-1]["ts"]) if rows else "",
        "power": [_num(r["power"]) for r in rows],
    }


# ---------------------------------------------------------------- speedtest
@app.get("/api/speedtest", dependencies=[Depends(auth)])
def speedtest_latest():
    """latest_query -> down, up [Mbit/s], ping [ms], ts  (una riga)"""
    rows = query(SPEEDTEST, "Speedtest", "latest_query")
    if not rows:
        return {"down": None, "up": None, "ping": None, "ts": ""}
    r = rows[0]
    return {"down": _num(r["down"]), "up": _num(r["up"]), "ping": _num(r["ping"]), "ts": _ts(r["ts"]),
            "server": str(col(r, "server") or "")[:30]}


@app.get("/api/speedtest/history", dependencies=[Depends(auth)])
def speedtest_history(limit: int = Query(48, ge=2, le=240)):
    rows = list(reversed(query(SPEEDTEST, "Speedtest", "history_query", {"limit": limit})))
    return {
        "first_ts": _ts(rows[0]["ts"]) if rows else "",
        "last_ts": _ts(rows[-1]["ts"]) if rows else "",
        "down": [_num(r["down"]) for r in rows],
        "up": [_num(r["up"]) for r in rows],
        "ping": [_num(r["ping"]) for r in rows],
    }


# ---------------------------------------------------------------- services
def systemd_state(unit: str) -> dict:
    p = run(["systemctl", "show", unit, "-p", "ActiveState", "-p", "SubState", "-p", "Description"])
    kv = dict(line.split("=", 1) for line in p.stdout.splitlines() if "=" in line)
    state = kv.get("ActiveState", "unknown")
    return {
        "kind": "systemd",
        "name": unit,
        "desc": kv.get("Description", "")[:40],
        "state": state,
        "sub": kv.get("SubState", ""),
        "ok": state == "active",
    }


def docker_ps() -> list[dict]:
    if not shutil.which("docker"):
        return []
    p = run(["docker", "ps", "-a", "--format", "{{json .}}"])
    out = []
    for line in p.stdout.splitlines():
        try:
            out.append(json.loads(line))
        except json.JSONDecodeError:
            pass
    return out


def docker_list() -> list[dict]:
    out = []
    for c in docker_ps():
        name = c.get("Names", "")
        if not DOCKER_ALL and name not in DOCKER_NAMES:
            continue
        state = c.get("State", "")
        out.append({
            "kind": "docker",
            "name": name,
            "desc": c.get("Image", "")[:40],
            "state": state,
            "sub": c.get("Status", "")[:30],
            "ok": state == "running",
        })
    seen = {c["name"] for c in out}
    for n in DOCKER_NAMES:
        if n not in seen:
            out.append({"kind": "docker", "name": n, "desc": "", "state": "missing", "sub": "", "ok": False})
    order = {n: i for i, n in enumerate(DOCKER_NAMES)}
    return sorted(out, key=lambda c: (order.get(c["name"], 999), c["name"]))


def check_allowed(kind: str, name: str) -> None:
    if kind == "systemd" and name in SYSTEMD_UNITS:
        return
    if kind == "docker":
        if name in DOCKER_NAMES:
            return
        if (DOCKER_ALL or DOCKER_ANY_ACTION) and any(c.get("Names") == name for c in docker_ps()):
            return
    raise HTTPException(403, "servizio non in whitelist")


@app.get("/api/services", dependencies=[Depends(auth)])
def services():
    items = [systemd_state(u) for u in SYSTEMD_UNITS] + docker_list()
    return {"services": items, "actions": ALLOW_ACTIONS}


@app.post("/api/services/{kind}/{name}/{action}", dependencies=[Depends(auth)])
def service_action(kind: str, name: str, action: str):
    if not ALLOW_ACTIONS:
        raise HTTPException(403, "azioni disabilitate")
    if action not in ACTIONS:
        raise HTTPException(400, "azione non valida")
    check_allowed(kind, name)
    if kind == "systemd":
        cmd = (["sudo", "-n"] if USE_SUDO else []) + ["systemctl", action, name]
    else:
        cmd = ["docker", action, name]
    p = run(cmd, timeout=60)
    msg = (p.stderr or p.stdout).strip().splitlines()
    return {"ok": p.returncode == 0, "msg": (msg[-1] if msg else "ok")[:MAX_LINE]}


@app.get("/api/services/{kind}/{name}/logs", dependencies=[Depends(auth)])
def service_logs(kind: str, name: str, n: int = Query(40, ge=1, le=200)):
    check_allowed(kind, name)
    if kind == "systemd":
        p = run(["journalctl", "-u", name, "-n", str(n), "--no-pager", "-o", "short-iso"])
        text = p.stdout or p.stderr
    else:
        p = run(["docker", "logs", "--tail", str(n), "--timestamps", name])
        text = p.stdout + p.stderr
    lines = [l.replace("\t", " ")[:MAX_LINE] for l in text.splitlines()][-n:]
    return {"lines": lines}


# ---------------------------------------------------------------- docker stats
def _pct(s: str) -> float:
    try:
        return round(float(s.strip().rstrip("%")), 1)
    except ValueError:
        return 0.0


def _size(s: str) -> int:
    s = s.strip()
    units = {"B": 1, "kB": 1e3, "KB": 1e3, "KiB": 1024, "MB": 1e6, "MiB": 1024**2, "GB": 1e9, "GiB": 1024**3,
             "TB": 1e12, "TiB": 1024**4}
    for u in sorted(units, key=len, reverse=True):
        if s.endswith(u):
            try:
                return int(float(s[: -len(u)]) * units[u])
            except ValueError:
                return 0
    return 0


@app.get("/api/docker", dependencies=[Depends(auth)])
def docker_stats():
    if not shutil.which("docker"):
        raise HTTPException(503, "docker non trovato")
    stats = {}
    p = run(["docker", "stats", "--no-stream", "--format", "{{json .}}"], timeout=30)
    for line in p.stdout.splitlines():
        try:
            s = json.loads(line)
        except json.JSONDecodeError:
            continue
        used, _, limit = s.get("MemUsage", "0B / 0B").partition("/")
        stats[s.get("Name", "")] = {"cpu": _pct(s.get("CPUPerc", "0")), "mem": _size(used), "mem_limit": _size(limit)}
    out = []
    for c in docker_ps():
        name = c.get("Names", "")
        st = stats.get(name, {})
        out.append({
            "name": name,
            "state": c.get("State", ""),
            "status": c.get("Status", "")[:30],
            "image": c.get("Image", "")[:40],
            "cpu": st.get("cpu", 0.0),
            "mem": st.get("mem", 0),
            "mem_limit": st.get("mem_limit", 0),
        })
    out.sort(key=lambda c: (c["state"] != "running", -c["cpu"], c["name"]))
    return {"containers": out, "actions": ALLOW_ACTIONS and (DOCKER_ANY_ACTION or DOCKER_ALL)}


# ---------------------------------------------------------------- pi-hole
_pihole_sid: dict = {"sid": None, "exp": 0.0}


def _http(method: str, url: str, body: dict | None = None, headers: dict | None = None, timeout: float = 6):
    data = json.dumps(body).encode() if body is not None else None
    req = urllib.request.Request(url, data=data, method=method, headers={"Content-Type": "application/json", **(headers or {})})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            raw = r.read()
            return r.status, (json.loads(raw) if raw else {})
    except urllib.error.HTTPError as e:
        try:
            return e.code, json.loads(e.read() or b"{}")
        except json.JSONDecodeError:
            return e.code, {}
    except (urllib.error.URLError, TimeoutError, OSError) as e:
        raise HTTPException(502, f"non raggiungibile: {e}")


def _pihole_v6(method: str, path: str, body: dict | None = None):
    base = PIHOLE.get("url", "http://127.0.0.1:80").rstrip("/")
    for attempt in range(2):
        if not _pihole_sid["sid"] or time.time() > _pihole_sid["exp"]:
            code, js = _http("POST", base + "/api/auth", {"password": PIHOLE.get("password", "")})
            sess = js.get("session", {})
            if code != 200 or not sess.get("valid"):
                raise HTTPException(502, f"Pi-hole login fallito ({code})")
            _pihole_sid["sid"] = sess.get("sid")
            _pihole_sid["exp"] = time.time() + max(60, int(sess.get("validity", 1800)) - 60)
        code, js = _http(method, base + path, body, {"X-FTL-SID": _pihole_sid["sid"] or ""})
        if code == 401 and attempt == 0:
            _pihole_sid["sid"] = None
            continue
        if code >= 400:
            raise HTTPException(502, f"Pi-hole HTTP {code}")
        return js
    raise HTTPException(502, "Pi-hole auth")


def _pihole_v5(params: str):
    base = PIHOLE.get("url", "http://127.0.0.1:80").rstrip("/")
    code, js = _http("GET", f"{base}/admin/api.php?{params}&auth={PIHOLE.get('api_token', '')}")
    if code >= 400:
        raise HTTPException(502, f"Pi-hole HTTP {code}")
    return js


def _pihole_cfg():
    if not PIHOLE.get("url"):
        raise HTTPException(503, "Pi-hole non configurato")
    return int(PIHOLE.get("version", 6))


@app.get("/api/pihole", dependencies=[Depends(auth)])
def pihole_summary():
    if _pihole_cfg() >= 6:
        s = _pihole_v6("GET", "/api/stats/summary")
        b = _pihole_v6("GET", "/api/dns/blocking")
        top = _pihole_v6("GET", "/api/stats/top_domains?blocked=true&count=5")
        q = s.get("queries", {})
        return {
            "blocking": b.get("blocking", "?"),
            "timer": b.get("timer"),
            "total": q.get("total", 0),
            "blocked": q.get("blocked", 0),
            "percent": _num(q.get("percent_blocked", 0)),
            "clients": s.get("clients", {}).get("active", 0),
            "gravity": s.get("gravity", {}).get("domains_being_blocked", 0),
            "top_blocked": [{"domain": d.get("domain", ""), "count": d.get("count", 0)} for d in top.get("domains", [])][:5],
        }
    s = _pihole_v5("summaryRaw")
    top = _pihole_v5("topItems=5")
    return {
        "blocking": s.get("status", "?"),
        "timer": None,
        "total": s.get("dns_queries_today", 0),
        "blocked": s.get("ads_blocked_today", 0),
        "percent": _num(s.get("ads_percentage_today", 0)),
        "clients": s.get("unique_clients", 0),
        "gravity": s.get("domains_being_blocked", 0),
        "top_blocked": [{"domain": d, "count": c} for d, c in list((top.get("top_ads") or {}).items())[:5]],
    }


@app.post("/api/pihole/{action}", dependencies=[Depends(auth)])
def pihole_action(action: str, seconds: int = Query(300, ge=0, le=86400)):
    if action not in ("enable", "disable"):
        raise HTTPException(400, "azione non valida")
    if _pihole_cfg() >= 6:
        body = {"blocking": action == "enable", "timer": (seconds or None) if action == "disable" else None}
        js = _pihole_v6("POST", "/api/dns/blocking", body)
        return {"ok": True, "blocking": js.get("blocking")}
    js = _pihole_v5("enable" if action == "enable" else f"disable={seconds}")
    return {"ok": True, "blocking": js.get("status")}


# ---------------------------------------------------------------- home assistant
_ha_cache: dict = {"t": 0.0, "states": []}


def _ha(method: str, path: str, body: dict | None = None):
    if not HA.get("url") or not HA.get("token"):
        raise HTTPException(503, "Home Assistant non configurato")
    code, js = _http(method, HA["url"].rstrip("/") + path, body, {"Authorization": f"Bearer {HA['token']}"}, timeout=8)
    if code == 401:
        raise HTTPException(502, "HA: token non valido")
    if code >= 400:
        raise HTTPException(502, f"HA HTTP {code}")
    return js


TOGGLE_DOMAINS = {"light", "switch", "fan", "input_boolean", "automation", "cover", "media_player", "climate"}
PRESS_DOMAINS = {"scene", "script", "button", "input_button"}


@app.get("/api/ha", dependencies=[Depends(auth)])
def ha_states():
    states = _ha("GET", "/api/states")
    wanted = list(HA.get("entities") or [])
    domains = set(HA.get("domains") or [])
    by_id = {s["entity_id"]: s for s in states}
    if wanted:
        sel = [by_id[e] for e in wanted if e in by_id]
    else:
        sel = sorted((s for s in states if s["entity_id"].split(".")[0] in (domains or (TOGGLE_DOMAINS | {"scene", "script"}))),
                     key=lambda s: s["entity_id"])[:60]
    out = []
    for s in sel:
        dom = s["entity_id"].split(".")[0]
        attr = s.get("attributes", {})
        out.append({
            "id": s["entity_id"],
            "name": str(attr.get("friendly_name", s["entity_id"]))[:40],
            "state": str(s.get("state", ""))[:20],
            "unit": str(attr.get("unit_of_measurement", ""))[:8],
            "action": "toggle" if dom in TOGGLE_DOMAINS else ("press" if dom in PRESS_DOMAINS else ""),
        })
    return {"entities": out}


@app.post("/api/ha/{entity_id}/toggle", dependencies=[Depends(auth)])
def ha_toggle(entity_id: str):
    allowed = list(HA.get("entities") or [])
    dom = entity_id.split(".")[0]
    if allowed and entity_id not in allowed:
        raise HTTPException(403, "entità non in lista")
    if dom in TOGGLE_DOMAINS:
        svc = ("homeassistant", "toggle")
    elif dom in PRESS_DOMAINS:
        svc = ("button", "press") if dom in ("button", "input_button") else (dom, "turn_on")
        if dom == "input_button":
            svc = ("input_button", "press")
    else:
        raise HTTPException(400, "entità non comandabile")
    _ha("POST", f"/api/services/{svc[0]}/{svc[1]}", {"entity_id": entity_id})
    time.sleep(0.4)
    st = _ha("GET", f"/api/states/{entity_id}")
    return {"ok": True, "state": st.get("state", "")}


# ---------------------------------------------------------------- comandi rapidi (job asincroni)
_jobs: dict[str, dict] = {}
_jobs_lock = threading.Lock()


def _cmd(cid: str) -> dict:
    for c in COMMANDS:
        if str(c.get("id")) == cid:
            return c
    raise HTTPException(404, "comando sconosciuto")


def _job_runner(job: dict, argv: list[str], timeout: int):
    try:
        proc = subprocess.Popen(argv, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1,
                                cwd=str(Path.home()), env={**os.environ, "TERM": "dumb"})
        job["pid"] = proc.pid
        deadline = time.time() + timeout

        def kill_on_timeout():
            while proc.poll() is None:
                if time.time() > deadline:
                    proc.kill()
                    job["lines"].append(f"*** timeout {timeout}s: terminato")
                    return
                time.sleep(0.5)

        threading.Thread(target=kill_on_timeout, daemon=True).start()
        assert proc.stdout
        for line in proc.stdout:
            job["lines"].append(line.rstrip("\n").replace("\t", "  ")[:MAX_LINE])
        job["rc"] = proc.wait()
    except Exception as e:  # noqa: BLE001
        job["lines"].append(f"*** errore: {e}")
        job["rc"] = -1
    job["done"] = True
    job["end"] = time.time()


@app.get("/api/commands", dependencies=[Depends(auth)])
def commands_list():
    return {"commands": [{"id": str(c.get("id")), "name": c.get("name", c.get("id")), "confirm": bool(c.get("confirm", False))}
                         for c in COMMANDS]}


@app.post("/api/commands/{cid}", dependencies=[Depends(auth)])
def command_run(cid: str):
    c = _cmd(cid)
    with _jobs_lock:
        for j in _jobs.values():
            if j["cid"] == cid and not j["done"]:
                return {"job": j["id"], "already": True}
        if c.get("root"):
            script = CMD_DIR / f"{cid}.sh"
            if not script.exists():
                raise HTTPException(500, "script root mancante: rilancia install.sh")
            argv = (["sudo", "-n"] if USE_SUDO else []) + [str(script)]
        else:
            argv = ["/bin/bash", "-c", str(c.get("cmd", "true"))]
        jid = secrets.token_hex(4)
        job = {"id": jid, "cid": cid, "name": c.get("name", cid), "lines": deque(maxlen=400), "done": False,
               "rc": None, "start": time.time(), "end": None}
        _jobs[jid] = job
        # tieni solo gli ultimi 10 job
        for old in sorted(_jobs.values(), key=lambda j: j["start"])[:-10]:
            if old["done"]:
                _jobs.pop(old["id"], None)
    threading.Thread(target=_job_runner, args=(job, argv, int(c.get("timeout", 300))), daemon=True).start()
    return {"job": jid}


@app.get("/api/jobs/{jid}", dependencies=[Depends(auth)])
def job_status(jid: str, since: int = 0):
    j = _jobs.get(jid)
    if not j:
        raise HTTPException(404, "job non trovato")
    lines = list(j["lines"])
    return {
        "name": j["name"],
        "done": j["done"],
        "rc": j["rc"],
        "elapsed": int((j["end"] or time.time()) - j["start"]),
        "total": len(lines),
        "lines": lines[since:] if since <= len(lines) else lines,
    }


# ---------------------------------------------------------------- host (stato per Wake-on-LAN)
def _tcp_probe(ip: str) -> bool:
    """Fallback senza ping: una porta che risponde (anche 'refused') = host acceso."""
    for port in (22, 445, 3389, 80, 135):
        try:
            with socket.create_connection((ip, port), timeout=0.4):
                return True
        except ConnectionRefusedError:
            return True
        except OSError:
            continue
    return False


def _ping(ip: str) -> bool:
    try:
        if run(["ping", "-c", "1", "-W", "1", ip], timeout=3).returncode == 0:
            return True
    except (subprocess.TimeoutExpired, FileNotFoundError):
        pass
    return _tcp_probe(ip)


@app.get("/api/hosts", dependencies=[Depends(auth)])
def hosts(ips: str = ""):
    targets = [i for i in ips.split(",") if i] or [h.get("ip") for h in WOL_HOSTS if h.get("ip")]
    targets = targets[:16]
    with ThreadPoolExecutor(max_workers=8) as ex:
        res = dict(zip(targets, ex.map(_ping, targets)))
    return {"hosts": [{"ip": ip, "up": up} for ip, up in res.items()]}


# ---------------------------------------------------------------- allarmi
def _safe(fn, default):
    try:
        return fn()
    except Exception:  # noqa: BLE001
        return default


@app.get("/api/alerts", dependencies=[Depends(auth)])
def alerts():
    out: list[dict] = []
    a = ALERTS

    def add(level: str, key: str, msg: str):
        out.append({"level": level, "key": key, "msg": msg[:60]})

    if a.get("services", True):
        for s in _safe(services, {"services": []})["services"]:
            if not s["ok"]:
                add("crit", f"svc:{s['name']}", f"{s['name'].removesuffix('.service')} {s['state']}")
    t = cpu_temp()
    if t is not None and t >= float(a.get("cpu_temp", 85)):
        add("warn", "cputemp", f"CPU {t:.0f}C")
    for d in disks():
        pct = 100 * d["used"] / max(1, d["total"])
        if pct >= float(a.get("disk_pct", 90)):
            add("warn", f"disk:{d['mount']}", f"Disco {d['mount']} {pct:.0f}%")
    m = meminfo()
    if 100 * m["used"] / max(1, m["total"]) >= float(a.get("mem_pct", 92)):
        add("warn", "mem", "RAM quasi piena")
    if GOVEE.get("db") and (rng := a.get("govee")):
        for s in _safe(govee_latest, {"sensors": []})["sensors"]:
            lim = rng.get(s["name"]) if isinstance(rng, dict) and s["name"] in rng else rng.get("default") if isinstance(rng, dict) else None
            if not lim or s["temp"] is None:
                continue
            lo, hi = lim
            if s["temp"] < lo or s["temp"] > hi:
                add("warn", f"govee:{s['name']}", f"{s['name']} {s['temp']}C (soglia {lo}-{hi})")
    if SPEEDTEST.get("db") and a.get("speed_down_min"):
        st = _safe(speedtest_latest, {})
        if st.get("down") is not None and st["down"] < float(a["speed_down_min"]):
            add("warn", "speed", f"Download basso {st['down']:.0f} Mbit/s")
    if MEROSS.get("db") and a.get("power_max"):
        for p in _safe(meross_latest, {"plugs": []})["plugs"]:
            if p["power"] is not None and p["power"] > float(a["power_max"]):
                add("warn", f"power:{p['name']}", f"{p['name']} {p['power']:.0f} W")
    return {"alerts": out}


if __name__ == "__main__":
    import uvicorn

    uvicorn.run(app, host=CFG.get("host", "0.0.0.0"), port=int(CFG.get("port", 8765)), log_level="warning")
