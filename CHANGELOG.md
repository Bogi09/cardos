# Changelog

## 1.3.0

First public release of CardOS, a home server control panel for the M5Stack Cardputer.

> **Pre-release:** this version builds, but it has not been tested on a real Cardputer yet. Keep a copy of
> your current firmware so you can go back.

### Highlights

- Server status, systemd and Docker control, logs, Pi-hole, sensor charts, alerts, Wake-on-LAN
- SSH terminal with xterm emulation
- Infrared control of an RGB LED strip, also from a web page
- English interface, with Italian available through `"lang": "it"`
- HTTPS certificates are verified before the token is sent

### Install

1. Copy `CardOS-1.3.0.bin` to the microSD card and install it with M5Launcher. The file is an application
   image: do not flash it at address 0x0.
2. Copy `config.example.json` to the card as `/cardos/config.json` and fill it in.
3. Install the agent on the server from `cardos-agent-1.3.0.tar.gz`.

The [README](https://github.com/Bogi09/cardos#install) has the full instructions and the security notes. Read
them before you install the agent.

### Licenses

CardOS is MIT licensed. The firmware includes LibSSH-ESP32 (LGPL-2.1) and other open-source libraries under
their own licenses. The source and the build files needed to rebuild it with other library versions are in
this repository.
