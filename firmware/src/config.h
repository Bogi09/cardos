// CardOS — default settings (overridden by /cardos/config.json on the microSD card)
#pragma once

#define CARDOS_VERSION "1.3.0"

// Fallback WiFi when there is no SD card
#define DEF_WIFI_SSID   ""
#define DEF_WIFI_PASS   ""

// Agent on the server (cardputer_agent.py)
#define DEF_AGENT_URL   "http://192.168.1.50:8765"
#define DEF_AGENT_TOKEN ""

// Default SSH host
#define DEF_SSH_NAME    "Home server"
#define DEF_SSH_HOST    "192.168.1.50"
#define DEF_SSH_PORT    22
#define DEF_SSH_USER    "user"

#define DEF_TZ          "CET-1CEST,M3.5.0,M10.5.0/3"   // Europe/Rome
#define DEF_BRIGHTNESS  90                              // 0-255

#define CONFIG_PATH     "/cardos/config.json"

// Cardputer microSD pins
#define SD_SCK  40
#define SD_MISO 39
#define SD_MOSI 14
#define SD_CS   12
