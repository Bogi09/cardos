# CardOS

Firmware that turns the [M5Stack Cardputer](https://docs.m5stack.com/en/core/Cardputer) (ESP32-S3) into
a pocket control panel for a self-hosted home server, plus the small server agent it talks to.

<p align="center"><img src="docs/images/home.png" width="480" alt="CardOS home screen: menu on the left, server status on the right"></p>

> The interface is available in English and Italian.

```
Cardputer (CardOS) ──Wi-Fi / HTTP + token──▶ cardos-agent (FastAPI, port 8765)
        │                                      systemd, Docker, SQLite sensors,
        │                                      Pi-hole, Home Assistant
        ├──────────SSH (libssh)────────────▶ sshd
        └──────────infrared (NEC)──────────▶ RGB LED strip
```

## Features

| Screen | What it does |
|---|---|
| Lights | RGB LED strip control over infrared |
| Govee | Temperature and humidity, with charts |
| Meross | Smart plug power and daily energy |
| Services | systemd units and containers: status, start, stop, restart, logs |
| Docker | CPU and RAM per container |
| System | CPU, temperature, RAM, disks |
| Pi-hole | Statistics, pause and resume blocking |
| Home Assistant | Lights, switches, scenes and sensors |
| Speedtest | Latest result and history |
| Commands | Predefined commands, with live output |
| Wake-on-LAN | Wake hosts and check whether they are up |
| Alerts | Background alerts for services, temperature, disk and power |
| Terminal | SSH terminal, 40×16, xterm emulation with 16 colors |

Govee, Meross and Speedtest read from SQLite databases that you already have. The agent does not
collect that data itself.

## Try it without a server

Demo mode shows every server screen with made-up data and sends nothing to your server. On the home screen,
press `D` to start or leave it, or set `"demo": true` in `config.json`. The SSH terminal and the LED strip
stay real.

## Screenshots

| | | |
|---|---|---|
| <img src="docs/images/services.png" width="270" alt="Services screen"><br>Services | <img src="docs/images/docker.png" width="270" alt="Docker containers screen"><br>Docker containers | <img src="docs/images/system.png" width="270" alt="System screen"><br>System |
| <img src="docs/images/chart.png" width="270" alt="Temperature and humidity chart screen"><br>Temperature and humidity chart | <img src="docs/images/meross.png" width="270" alt="Smart plug power screen"><br>Smart plug power | <img src="docs/images/pihole.png" width="270" alt="Pi-hole screen"><br>Pi-hole |
| <img src="docs/images/homeassistant.png" width="270" alt="Home Assistant screen"><br>Home Assistant | <img src="docs/images/lights.png" width="270" alt="LED strip screen"><br>LED strip | <img src="docs/images/commands.png" width="270" alt="Commands screen"><br>Commands |

Rendered on a PC from the firmware's own interface code, with the demo data. To regenerate them, run
`tools/screenshots/build.sh`.

## Install

### 1. Agent on the server

Requires Debian or similar, with systemd, `sudo`, `openssl` and `python3-venv`. The `docker` and
`systemd-journal` groups must exist.

```bash
cd agent
nano config.yaml            # edit BEFORE installing: services, database paths, commands
sudo ./install.sh "$USER"
```

The installer creates a virtual environment in `/opt/cardos-agent`, a systemd service, sudoers rules
for the listed units and commands, and a random token. It prints the token once. It is also stored in
`/opt/cardos-agent/config.yaml`.

The supplied `config.yaml` enables only basic monitoring and read-only commands. Optional sections
(sensors, Pi-hole, Home Assistant, root commands) are commented out: uncomment what you need. After installation, edit `/opt/cardos-agent/config.yaml` and run `install.sh`
again.

```bash
curl -H "X-Token: <token>" http://localhost:8765/api/system
```

### 2. Firmware on the Cardputer

Download the `.bin` file from [Releases](https://github.com/Bogi09/cardos/releases), or build it with
[PlatformIO](https://platformio.org/):

```bash
cd firmware
pio run                  # output: .pio/build/cardputer/firmware.bin
pio run -t upload        # flash over USB (replaces the current firmware)
```

With [M5Launcher](https://github.com/bmorcelli/Launcher), copy the `.bin` file to the microSD card and
install it from the **SD** menu.

### 3. Configuration on the microSD card

Copy `sd/cardos/config.example.json` to the card as `/cardos/config.json`, then fill in Wi-Fi,
`agent_url`, `token` and SSH hosts. Set `"lang"` to `"en"` (default) or `"it"`. Messages that come from the
agent, such as alerts, are always in English.

For an `https://` address, CardOS accepts certificates from Let's Encrypt, Google Trust Services and
SSL.com, the authorities Cloudflare uses. For any other authority, including your own, put its root
certificate (PEM, up to 16 KB) on the card and add `"ca_file": "/cardos/ca.pem"`.

For SSH key login, put a dedicated private key on the card and set its path, for example
`"key": "/cardos/id_ed25519"`. With no key and an empty `password`, CardOS asks for the password.

## Keys

| Where | Key | Action |
|---|---|---|
| Menus | `;` `.` | up / down |
| | `,` `/` | back / open (zoom in charts) |
| | Enter | open |
| | `` ` `` or Backspace | back |
| | `R` | refresh |
| Home | `0`–`9` | open one of the first ten screens |
| | `A` `T` `L` `H` | alerts, terminal, lights, Home Assistant |
| | `D` | demo mode on / off |
| Services | `L` | logs |
| Terminal | Ctrl + letter | control characters |
| | Fn + `;` `.` `,` `/` | arrow keys |
| | Fn + `` ` `` | Esc |
| | Fn + `1`…`=` | F1–F12 |
| | Opt + `Q` | disconnect |

## LED strip bridge

CardOS sends NEC infrared codes for one 24-key RGB controller. Edit `LED_CMDS` in
`firmware/src/led.cpp` for a different remote. While it runs, other devices on the network can use it:

- `GET /` opens a page with the colors
- `GET /api/send?k=red&n=1` sends a command
- `GET /api/state` returns the last command

## Security

Use CardOS on a trusted home network, and know these limits:

- **The token is powerful.** It can control services and run every command in `config.yaml`, including
  those marked `root: true`. Enable only what you need.
- **The agent's user belongs to the `docker` group**, which is effectively root access.
- **LAN traffic to the agent is plain HTTP**, so the token is not encrypted.
- **HTTPS certificates are verified** (chain and host name) when `agent_url` starts with `https://`.
  Expiry dates and revocation are not checked, because the Arduino core is built without date checks.
  If you expose the agent to the internet, the token is its only protection: add another layer if you can.
- **The LED web page has no authentication.** Anyone on the network can change the lights.
- **The microSD card holds secrets in clear text.** If you lose it, change the Wi-Fi password and the
  token, and revoke the SSH key.
- **SSH host keys** are trusted on first use, and CardOS warns you if one changes.

## Repository layout

```
firmware/   PlatformIO project for the Cardputer
agent/      FastAPI server agent, installer and systemd unit
sd/         Example configuration for the microSD card
docs/       Screenshots
tools/      Screenshot renderer
```

## Credits and license

CardOS was developed with the help of Claude. The code is released under the [MIT License](LICENSE).
Libraries keep their own licenses, including [LibSSH-ESP32](https://github.com/ewpa/LibSSH-ESP32)
(LGPL-2.1): check its terms before distributing compiled binaries.
