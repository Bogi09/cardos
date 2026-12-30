// SSH terminal: pick host -> authenticate (key from SD or password) -> VT100 40x16
#include "screens.h"
#include "settings.h"
#include "term.h"
#include <WiFi.h>
#include <Preferences.h>
#include "libssh_esp32.h"
#include <libssh/libssh.h>

static Term term;

class SshScreen : public Screen {
    enum Mode { PICK, TERM } mode = PICK;
    int sel = 0;
    ssh_session sess = nullptr;
    ssh_channel chan = nullptr;
    String hostLabel;
    uint32_t lastDraw = 0, lastBlink = 0;
    bool blink = true;

    void cleanup() {
        if (chan) {
            ssh_channel_close(chan);
            ssh_channel_free(chan);
            chan = nullptr;
        }
        if (sess) {
            ssh_disconnect(sess);
            ssh_free(sess);
            sess = nullptr;
        }
        mode = PICK;
    }

    void fail(const String& msg) {
        String e = sess ? String(ssh_get_error(sess)) : String();
        cleanup();
        app::toast(msg + (e.length() ? ": " + e : ""), th::ERR, 4000);
    }

    // Trust-on-first-use: stores the host key fingerprint in NVS
    bool verifyHostKey(const SshHost& h) {
        ssh_key key = nullptr;
        if (ssh_get_server_publickey(sess, &key) != SSH_OK) return false;
        unsigned char* hash = nullptr;
        size_t hlen         = 0;
        int rc              = ssh_get_publickey_hash(key, SSH_PUBLICKEY_HASH_SHA256, &hash, &hlen);
        ssh_key_free(key);
        if (rc != 0) return false;
        char* fp = ssh_get_fingerprint_hash(SSH_PUBLICKEY_HASH_SHA256, hash, hlen);
        ssh_clean_pubkey_hash(&hash);
        String fingerprint = fp ? fp : "";
        if (fp) ssh_string_free_char(fp);

        String id = h.host + ":" + h.port;
        char nvsKey[16];
        snprintf(nvsKey, sizeof(nvsKey), "hk%08lx", (unsigned long)crc32(id));
        Preferences prefs;
        prefs.begin("cardos-hk", false);
        String known = prefs.getString(nvsKey, "");
        bool ok      = true;
        if (known == fingerprint) {
            ok = true;
        } else {
            String q = known.length() ? tr("HOST KEY CHANGED!", "CHIAVE HOST CAMBIATA!") : tr("New host, trust it?", "Nuovo host, fidarsi?");
            app::render();
            // show the fingerprint (split over two lines)
            cv.fillRoundRect(6, 20, SCR_W - 12, 96, 5, th::PANEL);
            cv.drawRoundRect(6, 20, SCR_W - 12, 96, 5, known.length() ? th::ERR : th::WARN);
            cv.setFont(&fonts::Font2);
            cv.setTextColor(known.length() ? th::ERR : th::WARN);
            cv.drawString(q, 14, 26);
            cv.setFont(&fonts::Font0);
            cv.setTextColor(th::TEXT);
            cv.drawString(fingerprint.substring(0, 36), 14, 50);
            cv.drawString(fingerprint.substring(36), 14, 60);
            cv.setTextColor(th::DIM);
            cv.drawString(tr("Y = accept and save   N = cancel", "Y = accetta e salva   N = annulla"), 14, 96);
            cv.pushSprite(0, 0);
            ok = false;
            while (true) {
                M5Cardputer.update();
                Key k = inputPoll();
                if (k.is('y')) { ok = true; break; }
                if (k.is('n') || k.isBack()) break;
                delay(10);
            }
            if (ok) prefs.putString(nvsKey, fingerprint);
        }
        prefs.end();
        return ok;
    }

    static uint32_t crc32(const String& s) {
        uint32_t c = 0xFFFFFFFF;
        for (size_t i = 0; i < s.length(); i++) {
            c ^= (uint8_t)s[i];
            for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320 & -(c & 1));
        }
        return ~c;
    }

    bool authenticate(const SshHost& h) {
        // 1) private key from the SD card
        if (h.keyPath.length()) {
            String pem;
            if (sdReadFile(h.keyPath, pem)) {
                ssh_key pk = nullptr;
                const char* pass = h.passphrase.length() ? h.passphrase.c_str() : nullptr;
                if (ssh_pki_import_privkey_base64(pem.c_str(), pass, nullptr, nullptr, &pk) == SSH_OK) {
                    int rc = ssh_userauth_publickey(sess, nullptr, pk);
                    ssh_key_free(pk);
                    if (rc == SSH_AUTH_SUCCESS) return true;
                } else {
                    app::toast(tr("Invalid key", "Chiave non valida"), th::WARN);
                }
            } else {
                app::toast(tr("Key not found on SD", "Chiave non trovata su SD"), th::WARN);
            }
        }
        // 2) password (from config, or prompted)
        String pw = h.password;
        for (int attempt = 0; attempt < 3; attempt++) {
            if (!pw.length() || attempt > 0) {
                pw = "";
                if (!uiInput("Password " + h.user + "@" + h.host, pw, true)) return false;
            }
            app::busy(tr("Authenticating...", "Autenticazione..."));
            if (ssh_userauth_password(sess, nullptr, pw.c_str()) == SSH_AUTH_SUCCESS) return true;
            app::toast(tr("Wrong password", "Password errata"), th::ERR);
        }
        return false;
    }

    void connect(const SshHost& h) {
        if (WiFi.status() != WL_CONNECTED) {
            app::toast(tr("WiFi not connected", "WiFi non connesso"), th::ERR);
            return;
        }
        hostLabel = h.user + "@" + h.name;
        app::busy(tr("Connecting to ", "Connessione a ") + h.name + "...");
        sess = ssh_new();
        if (!sess) { app::toast(tr("ssh_new failed", "ssh_new fallito"), th::ERR); return; }
        long timeout = 10;
        int port     = h.port;
        ssh_options_set(sess, SSH_OPTIONS_HOST, h.host.c_str());
        ssh_options_set(sess, SSH_OPTIONS_PORT, &port);
        ssh_options_set(sess, SSH_OPTIONS_USER, h.user.c_str());
        ssh_options_set(sess, SSH_OPTIONS_TIMEOUT, &timeout);
        if (ssh_connect(sess) != SSH_OK) return fail(tr("Connection failed", "Connessione fallita"));
        if (!verifyHostKey(h)) { cleanup(); app::toast(tr("Cancelled", "Annullato"), th::WARN); return; }
        if (!authenticate(h)) return fail(tr("Authentication failed", "Autenticazione fallita"));

        chan = ssh_channel_new(sess);
        if (!chan || ssh_channel_open_session(chan) != SSH_OK) return fail(tr("Channel", "Canale"));
        if (ssh_channel_request_pty_size(chan, "xterm", Term::COLS, Term::ROWS) != SSH_OK) return fail("PTY");
        if (ssh_channel_request_shell(chan) != SSH_OK) return fail("Shell");

        term.reset();
        term.reply = [this](const char* s, size_t n) { if (chan) ssh_channel_write(chan, s, n); };
        mode = TERM;
        app::dirty();
    }

    void send(const char* s, size_t n) {
        if (chan) ssh_channel_write(chan, s, n);
    }
    void send(const char* s) { send(s, strlen(s)); }

    void termKey(const Key& k) {
        // Opt + Q = disconnect
        if (k.opt && k.is('q')) {
            cleanup();
            app::toast(tr("Disconnected", "Disconnesso"), th::WARN);
            return;
        }
        switch (k.type) {
            case Key::ENTER: send("\r"); return;
            case Key::BKSP: send("\x7f"); return;
            case Key::TAB: send("\t"); return;
            case Key::ESC: send("\x1b"); return;
            case Key::UP: send("\x1b[A"); return;
            case Key::DOWN: send("\x1b[B"); return;
            case Key::RIGHT: send("\x1b[C"); return;
            case Key::LEFT: send("\x1b[D"); return;
            case Key::DEL: send("\x1b[3~"); return;
            case Key::FKEY: {
                static const char* fk[12] = {"\x1bOP", "\x1bOQ", "\x1bOR", "\x1bOS", "\x1b[15~", "\x1b[17~",
                                             "\x1b[18~", "\x1b[19~", "\x1b[20~", "\x1b[21~", "\x1b[23~", "\x1b[24~"};
                send(fk[k.ch - 1]);
                return;
            }
            case Key::CHAR: {
                char c = k.ch;
                if (k.ctrl) {
                    // the library returns the shifted character while Ctrl is pressed
                    if (c >= 'a' && c <= 'z') c = c - 'a' + 1;
                    else if (c >= 'A' && c <= 'Z') c = c - 'A' + 1;
                    else if (c == '{' || c == '[') c = 0x1b;
                    else if (c == '|' || c == '\\') c = 0x1c;
                    else if (c == '}' || c == ']') c = 0x1d;
                    else if (c == '^' || c == '6') c = 0x1e;
                    else if (c == '_' || c == '-') c = 0x1f;
                    else if (c == ' ' || c == '@' || c == '2') c = 0;
                }
                if (k.alt) send("\x1b");
                send(&c, 1);
                return;
            }
            default: return;
        }
    }

public:
    const char* title() override { return tr("Terminal", "Terminale"); }
    bool fullscreen() override { return mode == TERM; }

    void key(const Key& k) override {
        if (mode == TERM) { termKey(k); return; }
        int n = cfg.ssh.size();
        if (k.isBack() || k.isLeft()) { app::pop(); return; }
        if (!n) return;
        if (k.isUp()) sel = (sel + n - 1) % n;
        else if (k.isDown()) sel = (sel + 1) % n;
        else if (k.isOk() || k.isRight()) connect(cfg.ssh[sel]);
        app::dirty();
    }

    void tick() override {
        if (mode != TERM) return;
        char buf[512];
        for (int i = 0; i < 8; i++) {  // drain the buffer without blocking the keyboard
            int n = ssh_channel_read_nonblocking(chan, buf, sizeof(buf), 0);
            if (n > 0) term.write((uint8_t*)buf, n);
            if (n < 0 || (n == 0 && ssh_channel_is_eof(chan))) {
                cleanup();
                app::toast(tr("Session ended", "Sessione terminata"), th::WARN);
                return;
            }
            if (n == 0) break;
        }
        uint32_t now = millis();
        if (now - lastBlink > 500) {
            lastBlink = now;
            blink     = !blink;
            term.dirty = true;
        }
        if (term.dirty && now - lastDraw > 33) {
            lastDraw = now;
            app::dirty();
        }
    }

    void draw() override {
        if (mode == TERM) {
            term.draw(0, 0, blink);
            // divider in the 7 px below the terminal
            cv.setFont(&fonts::Font0);
            cv.setTextColor(th::DIM);
            cv.drawFastHLine(0, Term::ROWS * 8, SCR_W, th::PANEL);
            return;
        }
        cv.setFont(&fonts::Font2);
        if (cfg.ssh.empty()) {
            cv.setTextColor(th::DIM);
            cv.drawString(tr("No hosts in config", "Nessun host in config"), 10, TOP + 20);
            return;
        }
        for (size_t i = 0; i < cfg.ssh.size() && i < 4; i++) {
            const SshHost& h = cfg.ssh[i];
            int y = TOP + 3 + i * 26;
            if ((int)i == sel) cv.fillRoundRect(3, y, SCR_W - 6, 24, 4, th::SEL);
            cv.setFont(&fonts::Font2);
            cv.setTextColor(th::TEXT);
            cv.drawString(h.name, 10, y + 1);
            cv.setFont(&fonts::Font0);
            cv.setTextColor(th::DIM);
            String auth = h.keyPath.length() ? tr("key", "chiave") : (h.password.length() ? "password" : tr("asks pwd", "chiede pwd"));
            cv.drawString(h.user + "@" + h.host + ":" + h.port + "  " + auth, 10, y + 16);
        }
        uiHint(tr("Enter connect   Opt+Q in terminal = quit", "Enter connetti   Opt+Q nel terminale = esci"));
    }
};

static SshScreen sSsh;
Screen* scrSsh = &sSsh;
