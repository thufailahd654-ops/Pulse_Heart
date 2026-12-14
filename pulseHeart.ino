/*
  ============================================================
   pulseHeart — full firmware (ESP32 DevKitC v4)
   MAX30003WING ECG  +  1.8" ST7735 TFT  +  2-channel LED heart
   +  live phone/laptop dashboard over Wi-Fi
  ============================================================

  THREE MODES (change MODE below):
    MODE_SIM  -> fake ECG + fake heartbeat. Needs ONLY the ESP32.
                 Use this NOW to finish the TFT, LEDs and dashboard.
    MODE_CAL  -> MAX30003's own built-in test signal (no electrodes).
                 Proves the wing wiring + SPI + data path.
    MODE_REAL -> your real heartbeat. Use when cable + electrodes arrive.

  LIBRARIES (Arduino IDE > Library Manager):
    - "Adafruit ST7735 and ST7789 Library"  (installs Adafruit GFX too)
    - "WebSockets" by Markus Sattler

  BOARD: Tools > Board > "ESP32 Dev Module"

  ---------------- WIRING ----------------
  MAX30003WING -> ESP32
    H1-2  3V3  -> 3V3        H1-4  GND  -> GND
    H1-11 SCK  -> GPIO18     H1-12 MOSI -> GPIO23
    H1-13 MISO -> GPIO19     H3-8  SSEL -> GPIO5
    H3-7  INTB -> GPIO4

  1.8" TFT (ST7735) -> ESP32
    VCC -> 3V3   (if screen stays blank, try 5V/VIN)
    GND -> GND
    CS  -> GPIO26
    RESET -> GPIO33
    A0 / DC -> GPIO27
    SDA -> GPIO23   (shared with MAX MOSI)
    SCK -> GPIO18   (shared with MAX SCK)
    LED -> 3V3      (backlight)

  LED heart
    Outline group -> GPIO25      Fill group -> GPIO17
    TODAY (no MOSFET): test with ONE LED per pin:
        GPIO -> 330R -> LED anode (long leg), LED cathode -> GND
    LATER (with IRLZ44N): GPIO -> 100R -> gate, 10k gate->GND,
        source -> GND, drain -> group's common cathode line.
    Same code for both: pin HIGH = LEDs ON.

  Electrodes (3.5 mm jack): tip=ECGP(+) left wrist, ring=ECGN(-) right
  wrist, sleeve=VCM third spot. Electrodes on body = battery power only.
*/

#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <WebSocketsServer.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

// ======================= SETTINGS =======================
enum Mode { MODE_SIM, MODE_CAL, MODE_REAL };
const Mode MODE = MODE_SIM;            // <-- change this

// Leave WIFI_SSID empty to make the ESP32 its own hotspot.
const char *WIFI_SSID = "";
const char *WIFI_PASS = "";
const char *AP_SSID   = "pulseHeart";  // hotspot name
const char *AP_PASS   = "pulse1234";   // min 8 characters

// Beat source in MODE_REAL:
//   false -> ESP32 finds the R spikes itself (fast, LEDs flash exactly on the spike)
//   true  -> use the MAX30003's built-in R-to-R detector
const bool USE_CHIP_BEATS = false;

// TFT type: most red 1.8" boards are BLACKTAB. If colours are
// inverted or there's a noisy border, try INITR_GREENTAB or INITR_REDTAB.
#define TFT_TAB INITR_BLACKTAB

// ======================= PINS ===========================
const int PIN_SCK = 18, PIN_MISO = 19, PIN_MOSI = 23;
const int PIN_MAX_CS = 5, PIN_INTB = 4;
const int PIN_TFT_CS = 26, PIN_TFT_DC = 27, PIN_TFT_RST = 33;
const int PIN_LED_OUTLINE = 25, PIN_LED_FILL = 17;

const int SPS = 128;                    // samples per second

// ======================= GLOBALS ========================
Adafruit_ST7735 tft(&SPI, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);
WebServer server(80);
WebSocketsServer webSocket(81);
IPAddress myIP;

float    bpmHist[4] = {0, 0, 0, 0};
int      bpmIdx = 0, bpmN = 0;
int      bpmShown = -1;
uint32_t lastBeatMs = 0;

void logMsg(const char *fmt, ...) {
  char buf[160];
  va_list a; va_start(a, fmt); vsnprintf(buf, sizeof(buf), fmt, a); va_end(a);
  Serial.print(buf);
}

// =========================================================
//                      MAX30003 DRIVER
// =========================================================
const uint8_t REG_STATUS = 0x01, REG_EN_INT = 0x02, REG_EN_INT2 = 0x03,
              REG_MNGR_INT = 0x04, REG_SW_RST = 0x08, REG_SYNCH = 0x09,
              REG_FIFO_RST = 0x0A, REG_INFO = 0x0F, REG_CNFG_GEN = 0x10,
              REG_CNFG_CAL = 0x12, REG_CNFG_EMUX = 0x14, REG_CNFG_ECG = 0x15,
              REG_CNFG_RTOR1 = 0x1D, REG_CNFG_RTOR2 = 0x1E,
              REG_ECG_FIFO = 0x21, REG_RTOR = 0x25;

const uint32_t ST_EINT = 1UL << 23, ST_EOVF = 1UL << 22, ST_RRINT = 1UL << 10;
SPISettings maxSPI(1000000, MSBFIRST, SPI_MODE0);

void regWrite(uint8_t reg, uint32_t v) {
  SPI.beginTransaction(maxSPI);
  digitalWrite(PIN_MAX_CS, LOW);
  SPI.transfer((uint8_t)(reg << 1));
  SPI.transfer((uint8_t)(v >> 16));
  SPI.transfer((uint8_t)(v >> 8));
  SPI.transfer((uint8_t)v);
  digitalWrite(PIN_MAX_CS, HIGH);
  SPI.endTransaction();
}

uint32_t regRead(uint8_t reg) {
  SPI.beginTransaction(maxSPI);
  digitalWrite(PIN_MAX_CS, LOW);
  SPI.transfer((uint8_t)((reg << 1) | 1));
  uint32_t v = (uint32_t)SPI.transfer(0xFF) << 16;
  v |= (uint32_t)SPI.transfer(0xFF) << 8;
  v |= SPI.transfer(0xFF);
  digitalWrite(PIN_MAX_CS, HIGH);
  SPI.endTransaction();
  return v;
}

bool maxInit(bool calMode) {
  regWrite(REG_SW_RST, 0);
  delay(100);
  uint32_t info = regRead(REG_INFO);
  logMsg("MAX30003 INFO = 0x%06lX\n", (unsigned long)info);
  if (info == 0x000000 || info == 0xFFFFFF) return false;

  regWrite(REG_CNFG_GEN, 0x080000);            // ECG on (ADI recommended)
  if (calMode) {
    // Internal test signal: 0.5 mV bipolar square wave, 1 Hz, 50% duty,
    // routed to the inputs with the electrode pins disconnected.
    regWrite(REG_CNFG_CAL,  0x704800);
    regWrite(REG_CNFG_EMUX, 0x3B0000);
  } else {
    regWrite(REG_CNFG_CAL,  0x000000);         // test signal OFF
    regWrite(REG_CNFG_EMUX, 0x000000);         // electrodes connected
  }
  regWrite(REG_CNFG_ECG,   0x805000);          // 128 sps, 0.5 Hz HPF, 40 Hz LPF
  regWrite(REG_CNFG_RTOR1, 0x3FC600);          // beat detector ON (EN_RTOR bit 15 set)
  regWrite(REG_CNFG_RTOR2, 0x202400);
  regWrite(REG_MNGR_INT,   0x380000);          // FIFO irq every 8 samples
  regWrite(REG_EN_INT,     0x800403);          // FIFO + beat irq on INTB
  regWrite(REG_EN_INT2,    0x000000);
  delay(10);

  uint32_t back = regRead(REG_CNFG_ECG);
  logMsg("CNFG_ECG readback 0x%06lX -> %s\n", (unsigned long)back,
         back == 0x805000 ? "OK" : "MISMATCH (check MOSI)");
  logMsg("CNFG_RTOR1 readback 0x%06lX\n", (unsigned long)regRead(REG_CNFG_RTOR1));

  regWrite(REG_FIFO_RST, 0);
  regWrite(REG_SYNCH, 0);
  return true;
}

void onSample(int32_t v);
void onBeat(float instBpm);

void maxService() {
  uint32_t st = regRead(REG_STATUS);
  if (st & ST_EOVF) { regWrite(REG_FIFO_RST, 0); return; }
  if (st & ST_EINT) {
    for (int i = 0; i < 32; i++) {
      uint32_t w = regRead(REG_ECG_FIFO);
      uint8_t etag = (w >> 3) & 0x07;
      if (etag == 0x06) break;                         // empty
      if (etag == 0x07) { regWrite(REG_FIFO_RST, 0); break; }
      onSample(((int32_t)(w << 8)) >> 14);             // 18-bit signed
      if (etag == 0x02 || etag == 0x03) break;         // last sample
    }
  }
  if (st & ST_RRINT) {
    uint32_t counts = (regRead(REG_RTOR) >> 10) & 0x3FFF;
    if (counts) {
      float bpm = 60000.0f / (counts * 7.8125f);
      logMsg("chip R-R beat: %.0f BPM\n", bpm);
      if (USE_CHIP_BEATS && bpm >= 30 && bpm <= 220) onBeat(bpm);
    }
  }
}

// =========================================================
//                  SIMULATED ECG (MODE_SIM)
// =========================================================
float gauss(float t, float a, float mu, float s) {
  float d = t - mu;
  return a * expf(-(d * d) / (2 * s * s));
}

// One heartbeat shape, t = seconds relative to the R peak.
float ecgShape(float t) {
  return gauss(t, 0.12f, -0.20f, 0.025f)   // P wave
       + gauss(t, -0.15f, -0.03f, 0.010f)  // Q
       + gauss(t, 1.00f,  0.00f, 0.012f)   // R
       + gauss(t, -0.25f,  0.03f, 0.010f)  // S
       + gauss(t, 0.30f,  0.25f, 0.040f);  // T wave
}

uint32_t simNextUs = 0;
float simT = 0, simLastR = -10, simNextR = 0.6f, simRR = 0.83f;

void simTick() {
  uint32_t now = micros();
  if ((int32_t)(now - simNextUs) < 0) return;
  simNextUs += 1000000UL / SPS;
  simT += 1.0f / SPS;

  if (simT >= simNextR) {
    simLastR = simNextR;
    float target = 72 + 6 * sinf(simT / 20.0f);           // slowly drifting BPM
    simRR = 60.0f / target + random(-20, 21) / 1000.0f;  // natural variation
    simNextR = simLastR + simRR;
    onBeat(60.0f / simRR);
  }
  float v = ecgShape(simT - simLastR) + ecgShape(simT - simNextR);
  onSample((int32_t)(v * 2500 + random(-40, 41)));
}

// =========================================================
//                     LED HEART
// =========================================================
const uint32_t LED_HZ = 20000;        // >=20 kHz: no flicker on phone video
const uint8_t  LED_BITS = 10;
const int ledPins[2] = {PIN_LED_OUTLINE, PIN_LED_FILL};

struct Kick { uint32_t at; float amp; bool pending; };
Kick  kicks[2][2];
float ledLvl[2] = {0, 0};
uint32_t ledLastMs = 0;

void ledBegin() {
  for (int c = 0; c < 2; c++) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(ledPins[c], LED_HZ, LED_BITS);
#else
    ledcSetup(c, LED_HZ, LED_BITS);
    ledcAttachPin(ledPins[c], c);
#endif
  }
}

void ledWrite(int c, uint32_t duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(ledPins[c], duty);
#else
  ledcWrite(c, duty);
#endif
}

// Outline flashes first, fill follows 60 ms later (ripple inward),
// then a smaller second "dub" pulse on both.
void ledBeat() {
  uint32_t t = millis();
  kicks[0][0] = {t,       1.00f, true};
  kicks[0][1] = {t + 180, 0.55f, true};
  kicks[1][0] = {t + 60,  1.00f, true};
  kicks[1][1] = {t + 240, 0.55f, true};
}

void ledTick() {
  uint32_t now = millis();
  float dt = (now - ledLastMs) / 1000.0f;
  ledLastMs = now;
  bool idle = (now - lastBeatMs) > 3000;
  float breathe = 0.08f + 0.06f * sinf(now / 600.0f);

  for (int c = 0; c < 2; c++) {
    for (int k = 0; k < 2; k++) {
      if (kicks[c][k].pending && (int32_t)(now - kicks[c][k].at) >= 0) {
        ledLvl[c] = fmaxf(ledLvl[c], kicks[c][k].amp);
        kicks[c][k].pending = false;
      }
    }
    ledLvl[c] *= expf(-dt / 0.12f);
    float lvl = idle ? fmaxf(ledLvl[c], breathe) : ledLvl[c];
    ledWrite(c, (uint32_t)(powf(lvl, 2.2f) * ((1 << LED_BITS) - 1)));
  }
}

// =========================================================
//                     TFT DISPLAY
// =========================================================
const int TW = 160, TH = 128;
const int TR_Y0 = 30, TR_H = 86;            // trace area
const uint16_t DARK_RED = 0x5000;
int   tx = 0, tpy = -1, tDecim = 0;
int32_t tSum = 0;
float tBase = 0, tPeak = 500;
uint32_t heartOnMs = 0;
bool heartLit = false;

void tftHeart(uint16_t col) {
  tft.fillCircle(136, 11, 6, col);
  tft.fillCircle(147, 11, 6, col);
  tft.fillTriangle(130, 13, 153, 13, 141, 26, col);
}

void tftStatus(const char *msg) {
  tft.fillRect(0, 119, TW, 9, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(0x8410);
  tft.setCursor(2, 120);
  tft.print(msg);
}

void tftBpm(int bpm) {
  if (bpm == bpmShown) return;
  bpmShown = bpm;
  tft.fillRect(0, 0, 120, 28, ST77XX_BLACK);
  tft.setTextColor(ST77XX_GREEN);
  tft.setTextSize(3);
  tft.setCursor(4, 4);
  if (bpm > 0) tft.print(bpm); else tft.print("--");
  tft.setTextSize(1);
  tft.setCursor(tft.getCursorX() + 4, 18);
  tft.print("BPM");
}

void tftBegin() {
  tft.initR(TFT_TAB);
  tft.setSPISpeed(20000000);
  tft.setRotation(1);                       // landscape 160x128
  tft.fillScreen(ST77XX_BLACK);
  tft.drawFastHLine(0, TR_Y0 - 2, TW, 0x2104);
  tftBpm(0);
  tftHeart(DARK_RED);
}

void tftPlot(int32_t v) {
  tSum += v;
  if (++tDecim < 2) return;                 // 2 samples per pixel -> 2.5 s/screen
  float s = tSum / 2.0f;
  tDecim = 0; tSum = 0;

  tBase += (s - tBase) * 0.01f;
  float d = s - tBase;
  tPeak = fmaxf(fabsf(d), tPeak * 0.995f);
  int y = TR_Y0 + TR_H / 2 - (int)(d / tPeak * TR_H * 0.42f);
  y = constrain(y, TR_Y0, TR_Y0 + TR_H - 1);

  int eraseW = min(6, TW - tx);
  tft.fillRect(tx, TR_Y0, eraseW, TR_H, ST77XX_BLACK);   // sweep bar
  if (tpy >= 0) tft.drawLine(tx - 1, tpy, tx, y, ST77XX_GREEN);
  tpy = y;
  if (++tx >= TW) { tx = 0; tpy = -1; }
}

void tftTick() {
  if (heartLit && millis() - heartOnMs > 150) { tftHeart(DARK_RED); heartLit = false; }
  if (millis() - lastBeatMs > 3000) tftBpm(0);
}

// =========================================================
//                 WEB DASHBOARD (Wi-Fi)
// =========================================================
const char INDEX_HTML[] PROGMEM = R"HTML(<!DOCTYPE html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>pulseHeart</title><style>
html,body{margin:0;height:100%;background:#03080a;color:#dfffe9;font-family:system-ui,sans-serif}
body{display:flex;flex-direction:column}
header{display:flex;align-items:center;justify-content:space-between;padding:14px 20px}
#t{font-size:13px;letter-spacing:.25em;color:#3f6;opacity:.75}
#r{display:flex;align-items:baseline;gap:10px}
#bpm{font-size:68px;font-weight:700;color:#3f6;font-variant-numeric:tabular-nums;text-shadow:0 0 18px #3f68}
#u{font-size:16px;color:#3f6;opacity:.7}
#h{font-size:42px;color:#ff3355;transition:transform .09s;text-shadow:0 0 16px #ff335588}
#h.b{transform:scale(1.4)}
canvas{flex:1;width:100%;min-height:0;background-color:#02110a;
background-image:linear-gradient(#0a3018 1px,transparent 1px),linear-gradient(90deg,#0a3018 1px,transparent 1px);
background-size:24px 24px}
#s{font-size:12px;padding:6px 20px;color:#6a8}
</style></head><body>
<header><div id="t">PULSEHEART &middot; ECG LEAD I</div>
<div id="r"><span id="h">&#10084;</span><span id="bpm">--</span><span id="u">BPM</span></div></header>
<canvas id="c"></canvas><div id="s">connecting&hellip;</div>
<script>
const c=document.getElementById('c'),g=c.getContext('2d'),R=devicePixelRatio||1;
let W,H,x=0,py=null;
function size(){W=c.width=c.clientWidth*R;H=c.height=c.clientHeight*R;x=0;py=null}
addEventListener('resize',size);size();
const SPS=128,SEC=4;let q=[],base=0,peak=500,lastBeat=0,carry=0,lt=performance.now();
const $=i=>document.getElementById(i);
function beat(b){$('bpm').textContent=Math.round(b);lastBeat=performance.now();
 $('h').classList.add('b');setTimeout(()=>$('h').classList.remove('b'),130)}
function connect(){const ws=new WebSocket('ws://'+location.hostname+':81/');
 ws.onopen=()=>$('s').textContent='live';
 ws.onclose=()=>{$('s').textContent='reconnecting…';setTimeout(connect,1000)};
 ws.onmessage=e=>{const m=e.data;
  if(m[0]=='s'){for(const v of m.slice(2).split(','))q.push(+v)}
  else if(m[0]=='b')beat(+m.slice(2))}}
function frame(t){
 let n=(t-lt)/1000*SPS+carry;lt=t;let k=Math.floor(n);carry=n-k;
 if(q.length>SPS/2)k+=q.length-SPS/4;
 const dx=W/(SPS*SEC);
 g.lineWidth=2.2*R;g.strokeStyle='#33ff66';g.shadowColor='#33ff66';g.shadowBlur=8*R;g.lineJoin='round';
 while(k-->0&&q.length){const v=q.shift();base+=(v-base)*0.004;const d=v-base;
  peak=Math.max(Math.abs(d),peak*0.999);const y=H/2-d/peak*H*0.38;
  g.clearRect(x,0,dx*14+2,H);
  if(py!==null){g.beginPath();g.moveTo(x-dx,py);g.lineTo(x,y);g.stroke()}
  py=y;x+=dx;if(x>=W){x=0;py=null}}
 if(performance.now()-lastBeat>3000)$('bpm').textContent='--';
 requestAnimationFrame(frame)}
connect();requestAnimationFrame(frame);
</script></body></html>)HTML";

char wsBuf[720];
int  wsLen = 0;
uint32_t wsLastFlush = 0;

void wsFlush() {
  if (wsLen > 0) { webSocket.broadcastTXT(wsBuf, wsLen); wsLen = 0; }
  wsLastFlush = millis();
}

void wsAddSample(int32_t v) {
  if (wsLen == 0) wsLen = snprintf(wsBuf, sizeof(wsBuf), "s:%ld", (long)v);
  else wsLen += snprintf(wsBuf + wsLen, sizeof(wsBuf) - wsLen, ",%ld", (long)v);
  if (wsLen > 640) wsFlush();
}

void wsBeat(float bpm) {
  wsFlush();                                  // keep samples in order
  char b[16];
  int n = snprintf(b, sizeof(b), "b:%d", (int)lroundf(bpm));
  webSocket.broadcastTXT(b, n);
}

void netBegin() {
  bool sta = false;
  if (strlen(WIFI_SSID) > 0) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 8000) delay(200);
    sta = (WiFi.status() == WL_CONNECTED);
  }
  if (sta) {
    myIP = WiFi.localIP();
  } else {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);
    myIP = WiFi.softAPIP();                   // usually 192.168.4.1
  }
  MDNS.begin("pulseheart");
  server.on("/", []() { server.send(200, "text/html", INDEX_HTML); });
  server.begin();
  webSocket.begin();
  logMsg("Dashboard: http://%s  (%s)\n", myIP.toString().c_str(),
         sta ? "your Wi-Fi" : "join hotspot 'pulseHeart', pass pulse1234");
}

// =========================================================
//                   SHARED EVENT HANDLERS
// =========================================================
// Software R-peak detector: adaptive threshold + 270 ms refractory period.
// Works with spikes pointing up or down.
float    detBase = 0, detPeak = 0;
uint32_t detCount = 0, detLastBeat = 0;
bool     detArmed = true;

void detectBeat(int32_t v) {
  detCount++;
  detBase += (v - detBase) * 0.02f;           // slow baseline
  float d = fabsf(v - detBase);
  detPeak = fmaxf(d, detPeak * 0.998f);       // tallest recent spike, slowly forgotten
  float thr = detPeak * 0.6f;
  uint32_t since = detCount - detLastBeat;

  if (detArmed && d > thr && since > (uint32_t)(SPS * 0.27f)) {
    if (detLastBeat > 0) {
      float bpm = 60.0f * SPS / since;
      if (bpm >= 30 && bpm <= 220) onBeat(bpm);
    }
    detLastBeat = detCount;
    detArmed = false;
  }
  if (!detArmed && d < thr * 0.5f) detArmed = true;
}

void onSample(int32_t v) {
  tftPlot(v);
  wsAddSample(v);
  if (MODE == MODE_REAL && !USE_CHIP_BEATS) detectBeat(v);
}

void onBeat(float inst) {
  bpmHist[bpmIdx] = inst;
  bpmIdx = (bpmIdx + 1) % 4;
  if (bpmN < 4) bpmN++;
  float sum = 0;
  for (int i = 0; i < bpmN; i++) sum += bpmHist[i];
  float bpm = sum / bpmN;
  lastBeatMs = millis();

  ledBeat();
  tftBpm((int)lroundf(bpm));
  tftHeart(ST77XX_RED); heartLit = true; heartOnMs = millis();
  wsBeat(bpm);
}

// =========================================================
//                        SETUP / LOOP
// =========================================================
void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PIN_MAX_CS, OUTPUT); digitalWrite(PIN_MAX_CS, HIGH);
  pinMode(PIN_TFT_CS, OUTPUT); digitalWrite(PIN_TFT_CS, HIGH);
  pinMode(PIN_INTB, INPUT_PULLUP);
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);

  tftBegin();
  tftStatus("booting...");
  ledBegin();

  const char *modeName = MODE == MODE_SIM ? "SIM" : MODE == MODE_CAL ? "CAL" : "REAL";
  logMsg("\npulseHeart starting, mode %s\n", modeName);

  if (MODE != MODE_SIM) {
    while (!maxInit(MODE == MODE_CAL)) {
      logMsg("MAX30003 not answering - check wiring\n");
      tftStatus("MAX30003 not found");
      delay(2000);
    }
  }

  netBegin();
  char st[40];
  snprintf(st, sizeof(st), "%s  %s", modeName, myIP.toString().c_str());
  tftStatus(st);
  simNextUs = micros();
}

void loop() {
  static uint32_t lastPoll = 0;

  if (MODE == MODE_SIM) {
    simTick();
  } else if (digitalRead(PIN_INTB) == LOW || millis() - lastPoll >= 20) {
    lastPoll = millis();
    maxService();
  }

  ledTick();
  tftTick();
  if (millis() - wsLastFlush >= 50) wsFlush();
  webSocket.loop();
  server.handleClient();
}
