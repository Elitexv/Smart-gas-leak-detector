
#define BLYNK_TEMPLATE_ID "TMPL2MBvTKEG0"
#define BLYNK_TEMPLATE_NAME "Elishas Gas leak"
#define BLYNK_AUTH_TOKEN "wTJR7TtMcRDH0GmM_-Sjs6unmOfN9DMj"

#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <BlynkSimpleEsp32.h>
#include <HTTPClient.h>
#include <UrlEncode.h>



const char* ssid = "Elitexv";
const char* password = "Elite113#";

// TWILIO CONFIG

const String TWILIO_ACCOUNT_SID = "AC262010cf1cebeb88a57c27471e38380a";
const String TWILIO_AUTH_TOKEN  = "a705f6651a0f7ed79d16746c37d8cb70";

const String TO_NUMBER   = "+2347060438205";
const String FROM_NUMBER = "+14155238886";

// ===============================
// HARDWARE PINS
// ===============================
#define MQ2_PIN        34
#define BUZZER_PIN     25
#define GAS_THRESHOLD  1200

// ===============================
// VARIABLES
// ===============================
int gasLevel = 0;
String alarmStatus = "SAFE";

unsigned long lastAlertTime = 0;
const unsigned long ALERT_COOLDOWN = 300000; // 5 mins

bool blynkNotificationSent = false; // Prevents spamming your phone with push alerts

AsyncWebServer server(80);
BlynkTimer blynkTimer; 

// ===============================
// ADVANCED UI HTML DASHBOARD
// ===============================
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>IoT Gas Shield Node</title>
<style>
    :root {
        --bg-color: #0f172a;
        --card-bg: #1e293b;
        --text-main: #f8fafc;
        --text-sub: #94a3b8;
        --safe-color: #10b981;
        --alert-color: #ef4444;
    }
    body {
        font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
        text-align: center;
        background: var(--bg-color);
        color: var(--text-main);
        margin: 0; padding: 20px;
        display: flex; justify-content: center; align-items: center;
        min-height: 100vh; box-sizing: border-box;
    }
    .container {
        background: var(--card-bg); width: 100%; max-width: 450px;
        padding: 30px; border-radius: 20px;
        box-shadow: 0 10px 25px rgba(0,0,0,0.3); border: 1px solid #334155;
    }
    h1 { font-size: 24px; margin: 0 0 5px 0; letter-spacing: 0.5px; }
    .subtitle { color: var(--text-sub); font-size: 14px; margin-bottom: 25px; }
    .gauge-wrapper { position: relative; width: 200px; height: 200px; margin: 0 auto 25px auto; }
    svg { transform: rotate(-90deg); }
    .circle-bg { fill: none; stroke: #334155; stroke-width: 12; }
    .circle-progress { fill: none; stroke: var(--safe-color); stroke-width: 12; stroke-linecap: round; transition: stroke-dashoffset 0.5s ease, stroke 0.5s ease; }
    .gauge-text-box { position: absolute; top: 50%; left: 50%; transform: translate(-50%, -50%); text-align: center; }
    .gauge-value { font-size: 42px; font-weight: 800; margin: 0; line-height: 1; }
    .gauge-unit { font-size: 12px; color: var(--text-sub); margin-top: 4px; }
    .status-badge { font-size: 18px; font-weight: 700; padding: 12px; border-radius: 12px; margin-top: 10px; letter-spacing: 1px; transition: all 0.4s ease; text-transform: uppercase; border: 1px solid transparent; }
    .status-safe { background: rgba(16, 185, 129, 0.15); color: var(--safe-color); border-color: rgba(16, 185, 129, 0.3); }
    .status-alert { background: rgba(239, 68, 68, 0.2); color: var(--alert-color); border-color: rgba(239, 68, 68, 0.4); animation: pulseBorder 1s infinite alternate; }
    .threshold-info { font-size: 13px; color: var(--text-sub); margin-top: 20px; background: #0f172a; padding: 8px; border-radius: 8px; display: inline-block; }
    @keyframes pulseBorder { 0% { box-shadow: 0 0 5px rgba(239, 68, 68, 0.2); } 100% { box-shadow: 0 0 15px rgba(239, 68, 68, 0.6); } }
</style>
</head>
<body>

<div class="container">
    <h1>Smart Gas Detector</h1>
    <div class="subtitle"> Elites Hybrid Sentinel Node (Blynk + Local Web)</div>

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

    <div id="statusBox" class="status-badge status-safe">
        SYSTEM SAFE
    </div>

    <div class="threshold-info">
        Alert Trigger Limit: <span style="color:#ef4444; font-weight:bold;">1200</span>
    </div>
</div>

<script>
const circle = document.getElementById("progressCircle");
const maxADC = 4095;
const maxCircumference = 534;

setInterval(() => {
    fetch('/data')
    .then(response => response.json())
    .then(data => {
        document.getElementById("gasValue").innerHTML = data.gas;
        let clampedGas = Math.min(Math.max(data.gas, 0), maxADC);
        let offset = maxCircumference - (clampedGas / maxADC) * maxCircumference;
        circle.style.dashoffset = offset;

        const box = document.getElementById("statusBox");
        if(data.status == "ALERT!") {
            box.innerHTML = "⚠️ LEAK DETECTED!";
            box.className = "status-badge status-alert";
            circle.style.stroke = "#ef4444";
        } else {
            box.innerHTML = "✅ SYSTEM SAFE";
            box.className = "status-badge status-safe";
            circle.style.stroke = "#10b981";
        }
    })
    .catch(err => console.error("Data polling error: ", err));
}, 1500);
</script>
</body>
</html>
)rawliteral";

// ===============================
// SEND WHATSAPP ALERT (TWILIO)
// ===============================
void sendTwilioWhatsApp(String message)
{
    if(WiFi.status() == WL_CONNECTED)
    {
        HTTPClient http;
        String url = "https://api.twilio.com/2010-04-01/Accounts/" + TWILIO_ACCOUNT_SID + "/Messages.json";
        http.begin(url);

        http.setAuthorization(TWILIO_ACCOUNT_SID.c_str(), TWILIO_AUTH_TOKEN.c_str());
        http.addHeader("Content-Type", "application/x-www-form-urlencoded");

        String postData = "To=whatsapp:" + urlEncode(TO_NUMBER) +
                          "&From=whatsapp:" + urlEncode(FROM_NUMBER) +
                          "&Body=" + urlEncode(message);

        int httpResponseCode = http.POST(postData);
        http.end();
    }
}

// =======================================================
// CLOUD STREAM DATA SYNC
// =======================================================
void syncBlynkTelemetry() 
{
    gasLevel = analogRead(MQ2_PIN);

    // Stream live value out to Virtual Pin V0 widget
    Blynk.virtualWrite(V0, gasLevel);

    if(gasLevel > GAS_THRESHOLD)
    {
        alarmStatus = "ALERT!";
        
        digitalWrite(BUZZER_PIN, HIGH);
        delay(150);
        digitalWrite(BUZZER_PIN, LOW);

        // 1. Trigger Blynk App Push Notification (Runs instantly once per leak event)
        if (!blynkNotificationSent) {
            Blynk.logEvent("gas_alert");
            blynkNotificationSent = true; 
            Serial.println("[Blynk Cloud] Push notification successfully logged.");
        }

        // 2. Trigger Twilio WhatsApp Notification Routine (with 5 min cooldown window)
        if(millis() - lastAlertTime > ALERT_COOLDOWN || lastAlertTime == 0)
        {
            String message = "🚨 GAS LEAK DETECTED!\nDangerous thresholds detected on Elishas Gas leak Node.\nCurrent Value: " + String(gasLevel);
            sendTwilioWhatsApp(message);
            lastAlertTime = millis();
        }
    }
    else
    {
        alarmStatus = "SAFE";
        digitalWrite(BUZZER_PIN, LOW);
        
        // Reset the push flag once the room is clear of gas
        blynkNotificationSent = false; 
    }
}

// ===============================
// SETUP
// ===============================
void setup()
{
    Serial.begin(115200);

    pinMode(MQ2_PIN, INPUT);
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);

    Serial.println("\nInitializing Global IoT Node Framework...");

    Blynk.begin(BLYNK_AUTH_TOKEN, ssid, password);
    
    Serial.println("Blynk Cloud Ecosystem linked successfully!");
    Serial.print("ESP32 Router IP Address: http://");
    Serial.println(WiFi.localIP());

    blynkTimer.setInterval(1000L, syncBlynkTelemetry);

    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
        request->send_P(200, "text/html", index_html);
    });

    server.on("/data", HTTP_GET, [](AsyncWebServerRequest *request) {
        String json = "{\"gas\":" + String(gasLevel) + ",\"status\":\"" + alarmStatus + "\"}";
        request->send(200, "application/json", json);
    });

    server.begin();
    Serial.println("Local Advanced Web Server Module Started.");
}


// MAIN OPERATION LOOP

void loop()
{
    Blynk.run();
    blynkTimer.run();
}