#include "led.h"
#include <WiFi.h>
#include "led_page.h"

const LedCmd LED_CMDS[] = {
    {"on", 0xF7C03F, '1', "Accendi", 0},             {"off", 0xF740BF, '0', "Spegni", 0},
    {"down", 0xF7807F, '-', "Luce -", 0},            {"up", 0xF700FF, '=', "Luce +", 0},
    {"red", 0xF720DF, 'r', "Rosso", 0xFF0000},       {"orange1", 0xF710EF, 0, "Arancio scuro", 0xFF4A00},
    {"orange2", 0xF730CF, 'o', "Arancio", 0xFF7A00}, {"amber", 0xF708F7, 0, "Ambra", 0xFFA800},
    {"yellow", 0xF728D7, 'y', "Giallo", 0xFFE600},   {"green2", 0xF7906F, 0, "Verde chiaro", 0x4BE36B},
    {"green", 0xF7A05F, 'g', "Verde", 0x00CC00},     {"teal", 0xF7B04F, 't', "Verde acqua", 0x1FD1A0},
    {"cyan", 0xF78877, 'c', "Ciano", 0x17C3E0},      {"cyan2", 0xF7A857, 0, "Ciano scuro", 0x0D86A8},
    {"lightblue", 0xF750AF, 0, "Azzurro", 0x4A8CFF}, {"blue", 0xF7609F, 'b', "Blu", 0x1122FF},
    {"violet", 0xF7708F, 0, "Viola scuro", 0x5A1FA8}, {"purple", 0xF748B7, 'v', "Viola", 0x9A2FD6},
    {"pink", 0xF76897, 'p', "Rosa", 0xFF4FB0},       {"white", 0xF7E01F, 'w', "Bianco", 0xFFFFFF},
    {"flash", 0xF7D02F, 'f', "Flash", 0},            {"strobe", 0xF7F00F, 's', "Strobo", 0},
    {"fade", 0xF7C837, 'd', "Dissolvi", 0},          {"smooth", 0xF7E817, 'm', "Sfuma", 0},
};
const int LED_N = sizeof(LED_CMDS) / sizeof(*LED_CMDS);

namespace led {
volatile int last = -1;
volatile uint32_t rev = 0;
// canale 4 = timer 2: il 7 e' della retroilluminazione e divide il timer con il 6
static const int PIN = 44, CH = 4;
struct Job { uint8_t i, n; };
static QueueHandle_t q;

static inline void mark(uint32_t us) { ledcWrite(CH, 85); delayMicroseconds(us); }
static inline void space(uint32_t us) { ledcWrite(CH, 0); delayMicroseconds(us); }
static void nec(uint32_t code) {
    mark(9000); space(4500);
    for (int i = 31; i >= 0; i--) { mark(560); space((code >> i) & 1 ? 1690 : 560); }
    mark(560); ledcWrite(CH, 0);
}
static void irTask(void*) {
    Job j;
    for (;;) {
        if (xQueueReceive(q, &j, portMAX_DELAY) != pdTRUE) continue;
        for (int r = 0; r < j.n; r++) { nec(LED_CMDS[j.i].code); vTaskDelay(pdMS_TO_TICKS(110)); }
        last = j.i; rev++;
    }
}
bool send(const char* k, int n) {
    if (!q) return false;
    for (int i = 0; i < LED_N; i++) if (!strcmp(k, LED_CMDS[i].k)) {
        Job j = {(uint8_t)i, (uint8_t)constrain(n, 1, 10)};
        return xQueueSend(q, &j, pdMS_TO_TICKS(500)) == pdTRUE;
    }
    return false;
}

static void reply(WiFiClient& c, int code, const char* type, const char* body, size_t len) {
    c.printf("HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
             code, code == 200 ? "OK" : code == 404 ? "Not Found" : "Bad Request", type, (unsigned)len);
    c.write((const uint8_t*)body, len);
}
static void serve(WiFiClient& c) {
    char l[160]; size_t n = 0; int nl = 0; bool first = true;
    uint32_t t = millis();
    while (c.connected() && millis() - t < 1500 && nl < 2) {   // prima riga in l, il resto si scarta
        int ch = c.read();
        if (ch < 0) { vTaskDelay(1); continue; }
        if (ch == '\n') { nl++; first = false; }
        else if (ch != '\r') { nl = 0; if (first && n < sizeof l - 1) l[n++] = ch; }
    }
    l[n] = 0;
    if (strncmp(l, "GET /", 5)) return;
    char* p = l + 4; char* e = strchr(p, ' '); if (e) *e = 0;
    if (!strcmp(p, "/")) reply(c, 200, "text/html; charset=utf-8", PAGE, sizeof(PAGE) - 1);
    else if (!strncmp(p, "/api/send?", 10)) {
        char k[16] = ""; int cnt = 1;
        for (char* s = strtok(p + 10, "&"); s; s = strtok(nullptr, "&")) {
            if (!strncmp(s, "k=", 2)) strlcpy(k, s + 2, sizeof k);
            else if (!strncmp(s, "n=", 2)) cnt = atoi(s + 2);
        }
        bool ok = send(k, cnt);
        const char* b = ok ? "{\"ok\":true}" : "{\"ok\":false}";
        reply(c, ok ? 200 : 400, "application/json", b, strlen(b));
    } else if (!strcmp(p, "/api/state")) {
        char b[80]; int i = last;
        snprintf(b, sizeof b, "{\"last\":\"%s\",\"rssi\":%d,\"app\":\"cardos\"}", i < 0 ? "-" : LED_CMDS[i].k, (int)WiFi.RSSI());
        reply(c, 200, "application/json", b, strlen(b));
    } else reply(c, 404, "text/plain", "no", 2);
}
static void webTask(void*) {
    static WiFiServer srv(80);
    while (WiFi.status() != WL_CONNECTED) vTaskDelay(pdMS_TO_TICKS(300));
    srv.begin();
    for (;;) {
        WiFiClient c = srv.available();
        if (c) { c.setNoDelay(true); serve(c); c.stop(); }
        else vTaskDelay(pdMS_TO_TICKS(15));
    }
}
void begin() {
    ledcSetup(CH, 38000, 8); ledcAttachPin(PIN, CH); ledcWrite(CH, 0);
    q = xQueueCreate(8, sizeof(Job));
    // core 1, sopra il loop: funziona anche mentre CardOS aspetta il server o e' in SSH
    xTaskCreatePinnedToCore(irTask, "ir", 2560, nullptr, 5, nullptr, 1);
    xTaskCreatePinnedToCore(webTask, "ledweb", 5120, nullptr, 2, nullptr, 1);
}
}  // namespace led
