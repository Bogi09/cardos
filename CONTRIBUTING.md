# Contributing

Bug reports, fixes and new screens are welcome.

1. Open an issue first for anything larger than a small fix.
2. Fork the repository and work on a branch.
3. Check that `pio run -d firmware` builds, and test on a real Cardputer if you change the firmware.
4. In the pull request, say what you changed and how you tested it.

**Never commit your own `config.json`, tokens, Wi-Fi passwords or SSH keys.** Use
`sd/cardos/config.example.json` as the reference, and remove private data from logs and screenshots.

## Adding a screen

Screens are classes derived from `Screen` (see `firmware/src/ui.h`).
`firmware/src/luci_screen.cpp` is a short, complete example. Declare the screen in `screens.h` and add
it to the menu in `HomeScreen` (`screens.cpp`). If it needs server data, add an endpoint to
`agent/cardputer_agent.py` with the `auth` dependency.

## Interface text

Wrap every text in `tr("English", "Italian")`. If you do not speak Italian, repeat the English text and say
so in the pull request. Keep strings short: the screen is 240 pixels wide.
