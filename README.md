# IoT Gas Shield Node: Hybrid Smart Gas Leakage Detection System

An intelligent, cloud-integrated embedded safety interaction shield engineered on the Espressif ESP32 dual-core platform. This system bridges localized edge audio tracking and low-latency responsive dashboard generation with multi-channel global cloud pipelines (Blynk IoT + Twilio WhatsApp REST API) to eliminate spatial isolation during domestic and industrial hazard events.

---

## 🚀 Architectural Overview

Unlike conventional monolithic IoT designs that rely completely on centralized cloud computing, this system utilizes a **hybrid edge-cloud architecture** powered by a 32-bit dual-core Xtensa processor running a deterministic, non-blocking finite state machine (FSM):

* **Core 0 (Networking & Local Web UI):** Manages a background, asynchronous event-driven local HTTP server (`ESPAsyncWebServer`). It serves a rich, real-time dark-mode vector ring gauge dashboard via dynamic JSON data endpoints (`/data`) without blocking execution.
* **Core 1 (Data Acquisition & Global Dispatches):** Handles high-frequency 12-bit ADC sampling of the electrochemical MQ-2 sensor array, processes digital filtering, drives the local acoustic passive piezoceramic buzzer loop, and communicates with external API gateways.

---

## 🛠️ Features

* **Dual-Core Multi-Threading:** Isolates time-critical hazard detection routines from network transport lag.
* **Asynchronous Local Web Server:** Direct browser monitoring access (`http://<esp32-ip-address>`) operating purely on the local network—completely functional even during wide-area network (WAN) outages.
* **Dynamic Vector UI:** Dark-mode dashboard using scalable vector graphics (SVG) with mathematical progress mapping:
    $$\text{offset} = 534 - \left(\frac{\text{Gas Value}}{4095}\right) \cdot 534$$
* **Blynk IoT Global Stream:** Continuous data sync over a lightweight publish/subscribe binary protocol coupled with instantaneous lock-screen push alerts.
* **Twilio WhatsApp Integration:** Secure RESTful HTTPS POST message dispatching with an algorithmic 5-minute cooldown mechanism to prevent payload flooding.
* **Anti-Spam State Flags:** Onboard state evaluation ensuring cloud events and messaging loops fire exactly once per hazard event.

---

## 📐 Hardware Circuit Connections

The system utilizes parallel power rail distribution to shield the ESP32 internal analog sampling arrays from voltage sags caused by the MQ-2 sensor's internal $150\text{ mA}$ nickel-chromium heating element.

| Component Part | Component Pin | ESP32 GPIO Pin | Electrical Specification / Configuration |
| :--- | :--- | :--- | :--- |
| **MQ-2 Gas Sensor** | VCC | VIN (+5V) | Direct parallel high-current power rail |
| **MQ-2 Gas Sensor** | GND | GND | Common reference ground bus |
| **MQ-2 Gas Sensor** | AO (Analog Out) | **GPIO 34** | High-impedance configuration (ADC1_CH6) |
| **Passive Piezo Buzzer**| Positive (+) | **GPIO 25** | DAC/Digital output driving 2.4kHz square waves |
| **Passive Piezo Buzzer**| Negative (-) | GND | Common reference ground bus |

> ⚠️ **Hardware Note:** Place a $100\mu\text{F}$ electrolytic capacitor across the primary 5V rail for low-frequency smoothing and a $0.1\mu\text{F}$ ceramic capacitor at GPIO 34 for high-frequency noise decoupling.

---

## 💻 Firmware Installation & Configuration

### Prerequisites
Ensure your development environment has the following libraries installed via the Arduino Library Manager:
* `Blynk` (by Volodymyr Shymanskyy)
* `ESPAsyncWebServer` (by Me-No-Dev)
* `AsyncTCP`
* `UrlEncode`

### IDE Environment Setup
Because this production binary coordinates multiple massive network stacks simultaneously, the compiled code takes up roughly **1.1 MB** of storage. 
1. Open the **Arduino IDE**.
2. Navigate to **Tools > Board** and choose your **ESP32 Dev Module**.
3. Go to **Tools > Upload Speed** and drop it down to **`115200`** (or `256000`) to guarantee transfer stability.
4. Go to **Tools > Partition Scheme** and switch it to **`Huge APP (3MB No OTA/1MB SPIFFS)`**. This reduces the application's storage footprint from 84% to a comfortable 37%.

### Credentials Update
Open the primary `.ino` sketch file and configure your local environment networks and cloud authentication details:

```cpp
// Blynk Cloud Authentication Details
#define BLYNK_TEMPLATE_ID   "YOUR_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "YOUR_TEMPLATE_NAME"
#define BLYNK_AUTH_TOKEN     "YOUR_AUTH_TOKEN"

// Local Wireless Router Access Parameters
const char* ssid     = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";

// Twilio REST API Account Gateway Credentials
const String TWILIO_ACCOUNT_SID = "YOUR_TWILIO_ACCOUNT_SID";
const String TWILIO_AUTH_TOKEN  = "YOUR_TWILIO_AUTH_TOKEN";
const String TO_NUMBER          = "+YOUR_TARGET_WHATSAPP_NUMBER";
const String FROM_NUMBER        = "+YOUR_TWILIO_SANDBOX_NUMBER";
