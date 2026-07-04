#define BLYNK_TEMPLATE_ID "xxx" // your blynk template id
#define BLYNK_TEMPLATE_NAME "Elishas Gas leak"
#define BLYNK_AUTH_TOKEN "xxx" // your blynk auth token

#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <BlynkSimpleEsp32.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <UrlEncode.h>

const char* ssid     = "xxx"; // your wifi ssid
const char* password = "xxx"; // your wifi password

// Twilio credentials
const String TWILIO_ACCOUNT_SID = "xxx";
const String TWILIO_AUTH_TOKEN  = "xxx";
const String TO_NUMBER          = "xxx"; // e.g. +1XXXXXXXXXX
const String FROM_NUMBER        = "xxx"; // your Twilio number

// Optional local web server auth (basic auth). Set both to "" to disable.
const char* WEB_USER = "";
const char* WEB_PASS = "";

// ================= HARDWARE =================
#define MQ2_PIN        34
#define BUZZER_PIN     25

// ================= TUNING =================
#define LEVEL_LOW_OFFSET        150   // baseline + this = LOW starts
#define LEVEL_MEDIUM_OFFSET     400   // baseline + this = MEDIUM starts
#define LEVEL_HIGH_OFFSET       800   // baseline + this = HIGH starts
#define LEVEL_CRITICAL_OFFSET   1400  // baseline + this = CRITICAL starts
#define HYSTERESIS_GAP       80     // must drop this far below a boundary to de-escalate
#define SMOOTH_SAMPLES       10     // rolling average window
#define WARMUP_MS            30000UL // MQ2 warm-up before trusting readings
#define CALIBRATION_MS       20000UL // how long to sample clean-air baseline after warm-up
const unsigned long ALERT_COOLDOWN = 300000UL; // 5 min between WhatsApp msgs

// ================= CALIBRATION STATE =================
int   baselineGas = 0;          // clean-air reading, set once at boot
bool  calibrated = false;
long  calSum = 0;
int   calCount = 0;
unsigned long calStartTime = 0;

// Levels are computed relative to baseline once calibration finishes.
int levelLowMin, levelMediumMin, levelHighMin, levelCriticalMin;

// ================= STATE =================
int   gasRaw = 0;
int   gasSmoothed = 0;
int   sampleBuf[SMOOTH_SAMPLES] = {0};
int   sampleIdx = 0;
bool  bufferFilled = false;

enum GasLevel { SAFE = 0, LOW = 1, MEDIUM = 2, HIGH = 3, CRITICAL = 4 };
GasLevel currentLevel = SAFE;
String alarmStatus = "SAFE";

unsigned long lastAlertTime = 0;
GasLevel lastNotifiedLevel = SAFE; // re-notify Blynk/Twilio when level escalates

// Non-blocking buzzer - pattern speed scales with severity
bool  buzzerOn = false;
unsigned long buzzerToggleAt = 0;
unsigned long buzzerOnMs  = 150;
unsigned long buzzerOffMs = 350;

const char* levelName(GasLevel lvl)
{
    switch (lvl) {
        case SAFE:     return "SAFE";
        case LOW:      return "LOW";
        case MEDIUM:   return "MEDIUM";
        case HIGH:     return "HIGH";
        case CRITICAL: return "CRITICAL";
        default:       return "SAFE";
    }
}

// Classify a reading into a level (no hysteresis applied here)
GasLevel classify(int value)
{
    if (!calibrated) return SAFE; // don't alarm before baseline is known
    if (value >= levelCriticalMin) return CRITICAL;
    if (value >= levelHighMin)     return HIGH;
    if (value >= levelMediumMin)   return MEDIUM;
    if (value >= levelLowMin)      return LOW;
    return SAFE;
}

unsigned long bootTime = 0;

AsyncWebServer server(80);
BlynkTimer blynkTimer;


const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>IoT Gas Shield Node</title>
<style>
    :root {
        --bg-color: #0f172a; --card-bg: #1e293b; --text-main: #f8fafc; --text-sub: #94a3b8;
        --safe-color: #10b981; --low-color: #84cc16; --medium-color: #f59e0b;
        --high-color: #f97316; --critical-color: #ef4444;
    }
    body { font-family:'Segoe UI',Tahoma,Geneva,Verdana,sans-serif; text-align:center;
        background:var(--bg-color); color:var(--text-main); margin:0; padding:20px;
        display:flex; justify-content:center; align-items:center; min-height:100vh; box-sizing:border-box; }
    .container { background:var(--card-bg); width:100%; max-width:450px; padding:30px;
        border-radius:20px; box-shadow:0 10px 25px rgba(0,0,0,0.3); border:1px solid #334155; }
    h1 { font-size:24px; margin:0 0 5px 0; letter-spacing:0.5px; }
    .subtitle { color:var(--text-sub); font-size:14px; margin-bottom:25px; }
    .gauge-wrapper { position:relative; width:200px; height:200px; margin:0 auto 25px auto; }
    svg { transform:rotate(-90deg); }
    .circle-bg { fill:none; stroke:#334155; stroke-width:12; }
    .circle-progress { fill:none; stroke:var(--safe-color); stroke-width:12; stroke-linecap:round;
        transition:stroke-dashoffset 0.5s ease, stroke 0.5s ease; }
    .gauge-text-box { position:absolute; top:50%; left:50%; transform:translate(-50%,-50%); text-align:center; }
    .gauge-value { font-size:42px; font-weight:800; margin:0; line-height:1; }
    .gauge-unit { font-size:12px; color:var(--text-sub); margin-top:4px; }
    .status-badge { font-size:18px; font-weight:700; padding:12px; border-radius:12px; margin-top:10px;
        letter-spacing:1px; transition:all 0.4s ease; text-transform:uppercase; border:1px solid transparent; }
    .status-safe { background:rgba(16,185,129,0.15); color:var(--safe-color); border-color:rgba(16,185,129,0.3); }
    .status-low { background:rgba(132,204,22,0.15); color:var(--low-color); border-color:rgba(132,204,22,0.3); }
    .status-medium { background:rgba(245,158,11,0.15); color:var(--medium-color); border-color:rgba(245,158,11,0.3); }
    .status-high { background:rgba(249,115,22,0.2); color:var(--high-color); border-color:rgba(249,115,22,0.4);
        animation:pulseBorder 1.2s infinite alternate; }
    .status-critical { background:rgba(239,68,68,0.25); color:var(--critical-color); border-color:rgba(239,68,68,0.5);
        animation:pulseBorder 0.6s infinite alternate; }
    .threshold-info { font-size:13px; color:var(--text-sub); margin-top:20px; background:#0f172a;
        padding:8px; border-radius:8px; display:inline-block; }
    @keyframes pulseBorder { 0%{box-shadow:0 0 5px rgba(239,68,68,0.2);} 100%{box-shadow:0 0 15px rgba(239,68,68,0.6);} }
</style>
</head>
<body>
<div class="container">
    <h1>Smart Gas Detector</h1>
    <div class="subtitle">Elites Hybrid Sentinel Node (Blynk + Local Web)</div>
    <div class="gauge-wrapper">
        <svg width="200" height="200">
            <circle class="circle-bg" cx="100" cy="100" r="85"></circle>
            <circle id="progressCircle" class="circle-progress" cx="100" cy="100" r="85" stroke-dasharray="534" stroke-dashoffset="534"></circle>
        </svg>
        <div class="gauge-text-box">
            <h1 id="gasValue">0</h1>
            <div class="gauge-unit">Value</div>
        </div>
    </div>
    <div id="statusBox" class="status-badge status-safe">SYSTEM SAFE</div>
    <div class="threshold-info" id="thresholdInfo">Calibrating...</div>
</div>
<script>
const circle = document.getElementById("progressCircle");
const maxADC = 4095;
const maxCircumference = 534;
setInterval(() => {
    fetch('/data').then(r => r.json()).then(data => {
        document.getElementById("gasValue").innerHTML = data.gas;
        let clamped = Math.min(Math.max(data.gas, 0), maxADC);
        let offset = maxCircumference - (clamped / maxADC) * maxCircumference;
        circle.style.strokeDashoffset = offset;
        const box = document.getElementById("statusBox");
        const levels = {
            "SAFE":     { text: "✅ SAFE",              cls: "status-safe",     color: "#10b981" },
            "LOW":      { text: "🟢 LOW",                cls: "status-low",      color: "#84cc16" },
            "MEDIUM":   { text: "🟡 MEDIUM",             cls: "status-medium",   color: "#f59e0b" },
            "HIGH":     { text: "🟠 HIGH",               cls: "status-high",     color: "#f97316" },
            "CRITICAL": { text: "🚨 CRITICAL LEAK!",     cls: "status-critical", color: "#ef4444" }
        };
        const lvl = levels[data.status] || levels["SAFE"];
        box.innerHTML = lvl.text;
        box.className = "status-badge " + lvl.cls;
        circle.style.stroke = lvl.color;

        const info = document.getElementById("thresholdInfo");
        if (!data.calibrated) {
            info.innerHTML = "Calibrating baseline, please wait...";
        } else {
            info.innerHTML = "Baseline " + data.baseline +
                " · LOW " + data.lowMin + " · MEDIUM " + data.mediumMin +
                " · HIGH " + data.highMin +
                " · <span style='color:#ef4444;font-weight:bold;'>CRITICAL " + data.criticalMin + "+</span>";
        }
    }).catch(err => console.error("Data polling error:", err));
}, 1500);
</script>
</body>
</html>
)rawliteral";


// Sends WhatsApp via Twilio; falls back to SMS if WhatsApp send fails.
void sendTwilioMessage(String message, bool viaWhatsApp)
{
    if (WiFi.status() != WL_CONNECTED) return;

    WiFiClientSecure client;
    client.setInsecure(); // skip cert validation (fine for Twilio's rotating certs on ESP32)

    HTTPClient http;
    String url = "https://api.twilio.com/2010-04-01/Accounts/" + TWILIO_ACCOUNT_SID + "/Messages.json";
    http.begin(client, url);
    http.setAuthorization(TWILIO_ACCOUNT_SID.c_str(), TWILIO_AUTH_TOKEN.c_str());
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");

    String toParam   = viaWhatsApp ? ("whatsapp:" + TO_NUMBER)   : TO_NUMBER;
    String fromParam = viaWhatsApp ? ("whatsapp:" + FROM_NUMBER) : FROM_NUMBER;

    String postData = "To=" + urlEncode(toParam) +
                       "&From=" + urlEncode(fromParam) +
                       "&Body=" + urlEncode(message);

    int code = http.POST(postData);
    http.end();

    Serial.printf("[Twilio] %s send result: %d\n", viaWhatsApp ? "WhatsApp" : "SMS", code);

    // Fallback to SMS if WhatsApp failed
    if (viaWhatsApp && code <= 0) {
        Serial.println("[Twilio] WhatsApp failed, falling back to SMS...");
        sendTwilioMessage(message, false);
    }
}


// Non-blocking buzzer pattern, called every loop
void updateBuzzer()
{
    if (currentLevel == SAFE) {
        if (buzzerOn) { digitalWrite(BUZZER_PIN, LOW); buzzerOn = false; }
        return;
    }

    // Faster beeping at higher severity
    switch (currentLevel) {
        case LOW:      buzzerOnMs = 100; buzzerOffMs = 900; break;
        case MEDIUM:   buzzerOnMs = 150; buzzerOffMs = 500; break;
        case HIGH:     buzzerOnMs = 150; buzzerOffMs = 200; break;
        case CRITICAL: buzzerOnMs = 300; buzzerOffMs = 80;  break;
        default: break;
    }

    unsigned long now = millis();
    if (now >= buzzerToggleAt) {
        buzzerOn = !buzzerOn;
        digitalWrite(BUZZER_PIN, buzzerOn ? HIGH : LOW);
        buzzerToggleAt = now + (buzzerOn ? buzzerOnMs : buzzerOffMs);
    }
}


void syncBlynkTelemetry()
{
    // Ignore sensor during MQ2 warm-up window
    if (millis() - bootTime < WARMUP_MS) {
        Serial.println("[MQ2] Warming up, skipping reading...");
        return;
    }

    // After warm-up, sample clean air for CALIBRATION_MS to set baseline
    if (!calibrated) {
        int raw = analogRead(MQ2_PIN);
        calSum += raw;
        calCount++;
        if (calStartTime == 0) calStartTime = millis();

        if (millis() - calStartTime >= CALIBRATION_MS) {
            baselineGas = calCount > 0 ? (calSum / calCount) : raw;

            levelLowMin      = baselineGas + LEVEL_LOW_OFFSET;
            levelMediumMin   = baselineGas + LEVEL_MEDIUM_OFFSET;
            levelHighMin     = baselineGas + LEVEL_HIGH_OFFSET;
            levelCriticalMin = baselineGas + LEVEL_CRITICAL_OFFSET;

            calibrated = true;
            Serial.printf("[MQ2] Calibration done. Baseline=%d  LOW>=%d MEDIUM>=%d HIGH>=%d CRITICAL>=%d\n",
                          baselineGas, levelLowMin, levelMediumMin, levelHighMin, levelCriticalMin);
        } else {
            Serial.printf("[MQ2] Calibrating... sample=%d\n", raw);
            return; // don't run alarm logic yet
        }
    }

    gasRaw = analogRead(MQ2_PIN);

    // Rolling average smoothing
    sampleBuf[sampleIdx] = gasRaw;
    sampleIdx = (sampleIdx + 1) % SMOOTH_SAMPLES;
    if (sampleIdx == 0) bufferFilled = true;

    int count = bufferFilled ? SMOOTH_SAMPLES : sampleIdx;
    long sum = 0;
    for (int i = 0; i < count; i++) sum += sampleBuf[i];
    gasSmoothed = count > 0 ? (sum / count) : gasRaw;

    Blynk.virtualWrite(V0, gasSmoothed);

    // Determine target level from raw classification
    GasLevel target = classify(gasSmoothed);

    // Hysteresis: only de-escalate once value drops a bit below the boundary
    // it would take to re-enter the current level, so it doesn't flicker
    // between two levels right at a threshold.
    if (target < currentLevel) {
        int reentryFloor;
        switch (currentLevel) {
            case CRITICAL: reentryFloor = levelCriticalMin; break;
            case HIGH:     reentryFloor = levelHighMin;     break;
            case MEDIUM:   reentryFloor = levelMediumMin;   break;
            case LOW:      reentryFloor = levelLowMin;      break;
            default:       reentryFloor = 0;                break;
        }
        if (gasSmoothed > reentryFloor - HYSTERESIS_GAP) {
            target = currentLevel; // stay put, not far enough below to drop
        }
    }

    currentLevel = target;
    alarmStatus = levelName(currentLevel);

    if (currentLevel == SAFE) {
        lastNotifiedLevel = SAFE;
        return;
    }

    // Notify Blynk whenever severity increases to a new level
    if (currentLevel > lastNotifiedLevel) {
        Blynk.logEvent("gas_alert", alarmStatus + " gas level detected: " + String(gasSmoothed));
        Serial.println("[Blynk Cloud] Push notification logged: " + alarmStatus);
        lastNotifiedLevel = currentLevel;
    }

    // Text/WhatsApp only for HIGH and CRITICAL, respecting cooldown
    if (currentLevel >= HIGH &&
        (lastAlertTime == 0 || millis() - lastAlertTime > ALERT_COOLDOWN)) {
        String icon = (currentLevel == CRITICAL) ? "🚨🚨" : "⚠️";
        String message = icon + " GAS LEVEL: " + alarmStatus +
                          "\nElishas Gas leak Node reading: " + String(gasSmoothed);
        sendTwilioMessage(message, true);
        lastAlertTime = millis();
    }
}


void setup()
{
    Serial.begin(115200);

    pinMode(MQ2_PIN, INPUT);
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);

    bootTime = millis();

    Serial.println("\nInitializing Gas Shield Node...");
    Blynk.begin(BLYNK_AUTH_TOKEN, ssid, password);
    Serial.print("ESP32 IP Address: http://");
    Serial.println(WiFi.localIP());

    blynkTimer.setInterval(1000L, syncBlynkTelemetry);

    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (strlen(WEB_USER) > 0 && !request->authenticate(WEB_USER, WEB_PASS))
            return request->requestAuthentication();
        request->send_P(200, "text/html", index_html);
    });

    server.on("/data", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (strlen(WEB_USER) > 0 && !request->authenticate(WEB_USER, WEB_PASS))
            return request->requestAuthentication();
        String json = "{\"gas\":" + String(gasSmoothed) +
                      ",\"status\":\"" + alarmStatus + "\"" +
                      ",\"calibrated\":" + String(calibrated ? "true" : "false") +
                      ",\"baseline\":" + String(baselineGas) +
                      ",\"lowMin\":" + String(levelLowMin) +
                      ",\"mediumMin\":" + String(levelMediumMin) +
                      ",\"highMin\":" + String(levelHighMin) +
                      ",\"criticalMin\":" + String(levelCriticalMin) + "}";
        request->send(200, "application/json", json);
    });

    server.begin();
    Serial.println("Local Web Server started.");
}


void loop()
{
    Blynk.run();
    blynkTimer.run();
    updateBuzzer();

    // basic WiFi reconnect watchdog
    static unsigned long lastWifiCheck = 0;
    if (millis() - lastWifiCheck > 10000) {
        lastWifiCheck = millis();
        if (WiFi.status() != WL_CONNECTED) {
            Serial.println("[WiFi] Disconnected, attempting reconnect...");
            WiFi.begin(ssid, password);
        }
    }
}
