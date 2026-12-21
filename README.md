# GRWM – Get Ready With Me Smart Wardrobe Mirror

A smart wardrobe mirror built on ESP32 hardware. A 7-inch touchscreen display shows live sensor readings from the wardrobe and lets the user control LEDs, the display backlight and a servo-driven wardrobe mechanism — with spoken "Opening" / "Closing" voice feedback.

**Capstone project** – Computer Engineering Technology, Seneca Polytechnic (2026)  
**Team:** Bhagavath Krishna, Gregory

---

## Demo

<!-- Add photos or a short GIF/video of the mirror here, e.g.: -->
<!-- ![GRWM mirror](images/mirror.jpg) -->

---

## Features

- **Live sensor dashboard** – ambient light (lux), distance (mm), temperature (°C), humidity (%), gesture detection (swipe) and servo state
- **Touchscreen controls** – automatic LED mode, manual red / green / blue LEDs, display backlight on/off, and servo toggle
- **Voice feedback** – plays "Opening" / "Closing" audio clips over I2S when the servo moves
- **Wireless link** – the display connects over Wi-Fi to a FireBeetle ESP32 controller and talks to it through a small HTTP API, with an optional wired UART mode
- **RFID clothing scanning** – scan tagged clothing items with an RFID reader
- **Custom UI** – glass-style dashboard with Wardrobe and Sensors tabs, drawn directly on the RGB panel
- **Connection status** – shows whether the sensor board is online and greys out controls when it isn't

---

## Hardware

| Part | Role |
|---|---|
| Elecrow CrowPanel 7" (ESP32-S3, 800×480 RGB, GT911 touch) | Main display and touch interface |
| DFRobot FireBeetle ESP32 | Sensor hub, LEDs and servo control, Wi-Fi access point |
| Light, distance, temperature/humidity and gesture sensors | Wardrobe readings |
| Servo motor | Opens / closes the wardrobe |
| RGB LEDs | Wardrobe lighting |
| I2S speaker / amplifier | Voice feedback |
| RFID reader | Clothing scanning |

---

## How it works

```
 [Sensors, LEDs, Servo]
          │
   FireBeetle ESP32  ── Wi-Fi AP "GRWM-Wardrobe" (192.168.4.1)
          │  HTTP
          ▼
 CrowPanel 7" ESP32-S3 touchscreen ── I2S speaker
```

The CrowPanel polls the FireBeetle every 700 ms:

| Endpoint | Method | Purpose |
|---|---|---|
| `/api/panel` | GET | Current output state (LEDs, backlight, servo) as bit flags |
| `/api/panel-sensors` | GET | Sensor readings: `DATA,lux,distance,temp,humidity,gesture,servo` |
| `/api/control` | POST | Send a command, e.g. `control=red&value=1` |

---

## Tech stack

- C++ with the Arduino framework (PlatformIO)
- ESP32-S3 / ESP32
- [LovyanGFX](https://github.com/lovyan03/LovyanGFX) for the RGB display and touch
- ESP32 Wi-Fi + HTTPClient
- I2S audio with compressed, base64-encoded voice clips
- I2C (touch controller and IO expander)

---

## Getting started

1. Install [VS Code](https://code.visualstudio.com/) with the [PlatformIO](https://platformio.org/) extension.
2. Clone this repository and open it in VS Code.
3. Flash the FireBeetle firmware first so the `GRWM-Wardrobe` Wi-Fi network is running.
4. Build and upload the CrowPanel firmware (`src/main.cpp`) to the CrowPanel.
5. Power both boards — the display should show **"FireBeetle data received"**.

---

## What I'd improve next

- Keep a history of scanned clothing items
- Outfit suggestions based on temperature and humidity
- Move Wi-Fi settings into a separate config file

---

## Authors

- **Bhagavath Krishna** – [github.com/thebhagavath](https://github.com/thebhagavath)
- **Gregory**
