# GRWM – Get Ready With Me Smart Wardrobe Mirror

A smart wardrobe built on two ESP32-S3 boards. A FireBeetle controller reads light, distance, temperature, humidity and gesture sensors, drives indicator LEDs and a servo-operated door, and hosts its own Wi-Fi network with a live web dashboard. A 7-inch CrowPanel touchscreen behind the mirror shows the readings, lets you control the wardrobe by touch, and says "Opening" / "Closing" through a speaker when the door moves.

**Capstone project** – TPJ655, Computer Engineering Technology, Seneca Polytechnic (2026)  
**Team:** Bhagavath Krishna, Gregory Onianwa

![CrowPanel showing live sensor readings](images/display-live-readings.jpg)

---

## What it does

- **Live sensor readings** – ambient light (BH1750), distance (VL53L0X), temperature and humidity (BME280), hand swipes (APDS-9960), all on one shared I²C bus
- **Automatic mode** – the sensors drive the indicator LEDs: green at 50 lux or brighter, blue when something is within 150 mm, red on a hand swipe (with hysteresis so the LEDs don't flicker)
- **Manual mode** – switch the red, green and blue LEDs from the dashboard or the touchscreen
- **Servo-operated door** – a physical button (interrupt-driven, debounced) or an on-screen button toggles the servo
- **Voice feedback** – the CrowPanel decodes compressed voice clips and plays "Opening" / "Closing" over I²S
- **Self-hosted Wi-Fi dashboard** – the FireBeetle runs its own access point (`GRWM-Wardrobe`) and serves a responsive web page at `http://192.168.4.1` with live readings and controls
- **Touchscreen UI** – custom glass-style interface drawn directly on the 800×480 RGB panel with LovyanGFX, with Wardrobe and Sensors tabs and a connection indicator
- **Start-up self-test** – all three LEDs flash twice on boot

---

## Photos

| Working prototype | Sensor breadboard |
|---|---|
| ![Prototype](images/prototype-setup.jpg) | ![Breadboard](images/sensor-breadboard.jpg) |

| Wardrobe model (Fusion 360) | Inside view |
|---|---|
| ![Wardrobe model](images/wardrobe-model.png) | ![Inside view](images/wardrobe-model-inside.png) |

---

## How it works

```
 BH1750 light   ─┐
 VL53L0X dist.  ─┤ I²C                          Wi-Fi AP "GRWM-Wardrobe"
 BME280 climate ─┼──── FireBeetle 2 ESP32-S3 ──────────────┬──────────────┐
 APDS-9960 gest.─┘      │        │                          │              │
                  button│   LEDs │ servo           CrowPanel 7" ESP32-S3   Phone / laptop
                                                   touchscreen + speaker   web dashboard
```

The FireBeetle reads its sensors every few hundred milliseconds without blocking, updates the LEDs and servo, and answers HTTP requests. Both the web page and the CrowPanel use the same small API:

| Endpoint | Method | Returns / does |
|---|---|---|
| `/` | GET | Web dashboard (HTML stored in flash) |
| `/api/state` | GET | JSON with all readings and output states (web dashboard) |
| `/api/panel` | GET | Output state as one bit-flag number (CrowPanel) |
| `/api/panel-sensors` | GET | `DATA,lux×10,distance,temp×10,humidity×10,gesture,servo` (CrowPanel) |
| `/api/control` | POST | `control=automatic|blue|green|red|screen|servo&value=0|1` |

Manual LED commands are refused with `409` while automatic mode is on. A wired UART link between the boards is also supported (`USE_WIRED_PANEL` in the CrowPanel code).

![Control flow](images/led-control-flow.png)

---

## Hardware design

As well as the firmware, we designed a custom single-sided main board in Autodesk Fusion for the full version of the wardrobe:

- 101.6 × 101.6 mm, one copper layer, no vias or jumper wires
- FireBeetle socketed in female headers; every module plugs in through a labelled Molex SL connector
- Single 5 V rail with 470 µF + 0.1 µF decoupling and a 1N5819 diode so USB-C programming is safe while powered
- Passed ERC/DRC and a full netlist check before fabrication

| Schematic | PCB layout | Gerber render |
|---|---|---|
| ![Schematic](images/schematic.png) | ![PCB layout](images/pcb-layout.png) | ![Gerber](images/pcb-gerber.png) |

---

## Repository layout

```
firebeetle/          Main controller firmware (DFRobot FireBeetle 2 ESP32-S3)
  platformio.ini
  src/main.cpp       Sensors, LEDs, servo, Wi-Fi access point, HTTP API
  src/dashboard.html Web dashboard (embedded in flash)
crowpanel/           Touchscreen firmware (Elecrow CrowPanel 7" ESP32-S3)
  platformio.ini
  src/main.cpp       Display, touch, Wi-Fi client, voice playback
  src/ui/            Early LVGL prototype screen designed in SquareLine Studio
                     (kept for reference, not compiled: build_src_filter = main.cpp)
  include/touch.h    GT911 touch configuration from the SquareLine prototype
images/              Photos, CAD model, schematic and PCB
```

---

## Build and run

1. Install [VS Code](https://code.visualstudio.com/) with the [PlatformIO](https://platformio.org/) extension.
2. Set the same Wi-Fi password (8+ characters) in `firebeetle/src/main.cpp` and `crowpanel/src/main.cpp` (`WIFI_PASSWORD`).
3. Open the `firebeetle` folder in PlatformIO, then build and upload to the FireBeetle.
4. Open the `crowpanel` folder, then build and upload to the CrowPanel.
5. Power both boards. The CrowPanel shows **"FireBeetle data received"** once connected.
6. For the web dashboard, join the `GRWM-Wardrobe` Wi-Fi network and open `http://192.168.4.1`.

---

## Tech stack

C/C++ (Arduino framework) · PlatformIO · LVGL / SquareLine Studio (prototype UI) · ESP32-S3 · FreeRTOS interrupts · I²C · I²S · UART · Wi-Fi access point + HTTP server · HTML/CSS/JavaScript · LovyanGFX · Autodesk Fusion (schematic, PCB, 3D model)

---

## Roadmap

Designed and wired on the PCB, firmware still to come:

- RFID garment scanning with a PN532 reader and NTAG213 tags
- Four-button navigation (Previous, Next, Select/Scan, Call for Assistance)
- Mirror LED strip, RGB status light and temperature-controlled fan
- Outfit suggestions and weather-based recommendations

---

## Authors

- **Bhagavath Krishna** – [github.com/thebhagavath](https://github.com/thebhagavath)
- **Gregory Onianwa**

Professor: Karen Craigs, Seneca Polytechnic
