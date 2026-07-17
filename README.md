# 🤖 IoT Smart Locker System using ESP32

An intelligent, secure, and context-aware parcel delivery locker built on the ESP32 platform. This project features dual-factor asymmetric authentication (Courier vs. Recipient), Telegram remote management, anti-tamper LDR sensing, and structural state machine programming.

---

## 🚀 Unique Features

* **Asymmetric Access Control:** Implements a distinct physical credential system. The **Courier** tag grants one-time use access per session, transforming the state machine into an active verification loop. The **Recipient** card retains permanent access rights.
* **Dual-Layer Remote Override:** Full integration with the Telegram Bot API allows real-time status monitoring, remote locking/unlocking, and digital hardware resets over a secured Wi-Fi network.
* **LDR-Based Tamper Detection:** Continuously measures ambient light values to establish a rolling baseline. Rapid shifts (`SPIKE_THRESHOLD`) trigger an audible and visual lock down if executed outside an authorized user state.

---

## ⚙️ Configuration & Credentials Setup

Before uploading or compiling the code, you **must** update the placeholder credentials in the sketch to match your local setup. Look for these variables near the top of `Smart-Locker-ESP32.ino`:

```cpp
// Change these to your local WiFi credentials
const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";

// Replace with your actual Telegram Bot Token and Chat ID
#define BOTtoken "YOUR_TELEGRAM_BOT_TOKEN"
#define CHAT_ID "YOUR_TELEGRAM_CHAT_ID"
```

---

## 🛠️ Hardware Wiring Mapping

| Component | Component Pin | ESP32 GPIO Pin | Description / Notes |
| :--- | :--- | :--- | :--- |
| **Power Rail** | VCC | **3.3V / 5V** | 3.3V for RFID & LDR; 5V for Servo, Buzzer, & LCD |
| **Ground Rail**| GND | **GND** | Shared common ground for all peripherals |
| **LCD 16x2** | RS / EN | **GPIO 4 / GPIO 5** | Parallel execution configuration |
| **LCD 16x2** | D4, D5, D6, D7| **GPIO 18, 19, 21, 22** | 4-bit parallel data transmission array |
| **RFID-RC522** | SDA (SS) / RST | **GPIO 32 / GPIO 22** | Custom SPI Configuration |
| **RFID-RC522** | SCK / MOSI / MISO | **GPIO 25 / 26 / 27** | Hardware remap for internal SPI bus |
| **LDR Sensor** | OUT (Analog) | **GPIO 35** | Continuous ADC parsing for safety tracking |
| **Servo Motor**| PWM Signal | **GPIO 33** | Dynamic position lock drive ($0^{\circ}$ to $90^{\circ}$) |
| **Push Button**| Signal Pin | **GPIO 21** | Built-in software debounced manual override |
| **Piezo Buzzer**| Signal (+) | **GPIO 26** | Audio alert state reporting |
| **Red LED** | Anode (+) | **GPIO 12** | Inline $220\Omega$ resistor required |
| **Green LED** | Anode (+) | **GPIO 2** | Inline $220\Omega$ resistor required |
| **White LED** | Anode (+) | **GPIO 4** | Inline $220\Omega$ resistor required |

---

## ⚙️ Core State Engine

The logic governs five primary operations to prevent race conditions or unexpected physical unlocks:
1. **Idle State:** System locked, tracking LDR deviations, waiting for authenticated physical taps or digital Telegram hooks.
2. **Courier Tap 1:** Unlock granted, local timer window activates (`TAP_TIMEOUT`). 
3. **Courier Tap 2:** System locks, flags the drop-off complete, shifts clearance rights over to the Recipient.
4. **Recipient Tap:** Grants permanent clearance access to empty locker contents, resetting the cycle.
5. **Tamper Event:** Triggered if physical locker enclosure boundaries are breached out-of-turn. Drops out of loop to run local warnings until hard-reset by localized buttons or secure Telegram packets.

---

## 📦 Firmware Dependencies
Ensure you install these libraries in your IDE before compiling:
* `ESP32Servo`
* `MFRC522`
* `LiquidCrystal`
* `UniversalTelegramBot`
