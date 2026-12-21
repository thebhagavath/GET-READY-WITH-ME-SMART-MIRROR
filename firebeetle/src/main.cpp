#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_APDS9960.h>
#include <Adafruit_VL53L0X.h>
#include <Adafruit_BME280.h>
#include <esp_arduino_version.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <math.h>
#include <stdio.h>

#include <WiFi.h>
#include <WebServer.h>

constexpr int SDA_PIN = 1;
constexpr int SCL_PIN = 2;
constexpr int SCREEN_TX = 17;  // SCK to CrowPanel IO38
constexpr int BUTTON_PIN = 4;  // A0
constexpr int SERVO_PIN = 9;   // D7

constexpr int GESTURE_LED = 21;   // D13
constexpr int LIGHT_LED = 12;     // D12
constexpr int DISTANCE_LED = 13;  // D11
constexpr int LED_PINS[] = {DISTANCE_LED, LIGHT_LED, GESTURE_LED};

constexpr uint8_t APDS_ADDRESS = 0x39;
constexpr uint8_t APDS_FIFO_LEVEL = 0xAE;
constexpr uint8_t APDS_FIFO_DATA = 0xFC;
constexpr uint8_t TOF_ADDRESS = 0x29;
constexpr int MISSING = -9999;

constexpr bool CONTINUOUS_SERVO = false;
constexpr int HOME_US = 1200;
constexpr int MOVED_US = 1800;
constexpr int STOP_US = 1500;
constexpr int FORWARD_US = 1650;
constexpr int REVERSE_US = 1350;
constexpr unsigned long SERVO_RUN_MS = 750;
constexpr int PWM_CHANNEL = 0;
constexpr int PWM_BITS = 14;

// Local Wi-Fi and HTTP server.
// References: https://github.com/espressif/arduino-esp32/blob/master/docs/en/api/wifi.rst
// https://github.com/espressif/arduino-esp32/tree/master/libraries/WebServer/examples/HelloServer
constexpr char WIFI_NAME[] = "GRWM-Wardrobe";
constexpr char WIFI_PASSWORD[] = "CHANGE_ME_2026";  // Must match crowpanel/src/main.cpp (8+ characters)
WebServer dashboard(80);

// PlatformIO embeds the standalone HTML file in flash with these linker symbols.
extern const char dashboardStart[] asm("_binary_src_dashboard_html_start");
extern const char dashboardEnd[] asm("_binary_src_dashboard_html_end");

HardwareSerial panelSerial(1);
Adafruit_APDS9960 apds;
Adafruit_VL53L0X tof;
Adafruit_BME280 bme;

bool busReady = false;
bool apdsReady = false;
bool tofReady = false;
uint8_t bmeAddress = 0;

bool automaticMode = true;
bool BlueLed = false;
bool ledSwitch = false;
bool RedLed = false;
bool ScreenOn = true;

bool lightLedOn = false;
bool distanceLedOn = false;
bool gestureLedOn = false;
bool swipeSinceReport = false;
unsigned long gestureLedStartedAt = 0;

uint8_t lightAddress = 0;
bool lightPending = false;
unsigned long lastLightRequest = 0;
unsigned long lightStartedAt = 0;
float lux = -1.0f;

int distanceMm = -1;
uint8_t distanceStatus = 255;
unsigned long lastDistanceRequest = 0;

float temperatureC = NAN;
float humidityPercent = NAN;
unsigned long lastClimateReading = 0;

bool servoReady = false;
bool servoMoved = false;
bool servoRunning = false;
unsigned long servoStartedAt = 0;

portMUX_TYPE buttonMux = portMUX_INITIALIZER_UNLOCKED;
volatile bool buttonPending = false;

struct GestureWindow {
  bool active = false;
  int horizontalMin = 0;
  int horizontalMax = 0;
  int verticalMin = 0;
  int verticalMax = 0;
  unsigned long startedAt = 0;
};

GestureWindow gesture;

void applyLedOutputs() {
  const bool manual = !automaticMode;

  digitalWrite(DISTANCE_LED, (manual ? BlueLed : distanceLedOn) ? HIGH : LOW);
  digitalWrite(LIGHT_LED, (manual ? ledSwitch : lightLedOn) ? HIGH : LOW);
  digitalWrite(GESTURE_LED, (manual ? RedLed : gestureLedOn) ? HIGH : LOW);
}

void sendScreenState() {
  const bool visible = ScreenOn;
  panelSerial.printf("SCREEN,%d\n", visible ? 1 : 0);
}

void ARDUINO_ISR_ATTR onButtonPressed() {
  static TickType_t lastPressTick = 0;
  static bool havePress = false;

  const TickType_t now = xTaskGetTickCountFromISR();
  if (havePress && now - lastPressTick < pdMS_TO_TICKS(80)) return;

  havePress = true;
  lastPressTick = now;

  portENTER_CRITICAL_ISR(&buttonMux);
  buttonPending = true;
  portEXIT_CRITICAL_ISR(&buttonMux);
}

void writeServoPulse(int pulseUs) {
  constexpr uint32_t PERIOD_US = 20000;
  const uint32_t duty =
      (pulseUs * (1UL << PWM_BITS) + PERIOD_US / 2) / PERIOD_US;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(SERVO_PIN, duty);
#else
  ledcWrite(PWM_CHANNEL, duty);
#endif
}

void setupServo() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  servoReady = ledcAttach(SERVO_PIN, 50, PWM_BITS);
#else
  servoReady = ledcSetup(PWM_CHANNEL, 50, PWM_BITS) > 0;
  if (servoReady) ledcAttachPin(SERVO_PIN, PWM_CHANNEL);
#endif

  if (!servoReady) {
    Serial.println("Servo PWM failed to start.");
    return;
  }

  writeServoPulse(CONTINUOUS_SERVO ? STOP_US : HOME_US);
  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), onButtonPressed, FALLING);
}

void updateServo() {
  if (!servoReady) return;

  portENTER_CRITICAL(&buttonMux);
  const bool pressed = buttonPending;
  buttonPending = false;
  portEXIT_CRITICAL(&buttonMux);

  const unsigned long now = millis();

  if (pressed) {
    servoMoved = !servoMoved;

    if (CONTINUOUS_SERVO) {
      writeServoPulse(servoMoved ? FORWARD_US : REVERSE_US);
      servoStartedAt = now;
      servoRunning = true;
    } else {
      writeServoPulse(servoMoved ? MOVED_US : HOME_US);
    }

    panelSerial.printf("SERVO,%d\n", servoMoved ? 1 : 0);
  }

  if (servoRunning && now - servoStartedAt >= SERVO_RUN_MS) {
    writeServoPulse(STOP_US);
    servoRunning = false;
  }
}

bool responds(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

bool sendLightCommand(uint8_t command) {
  Wire.beginTransmission(lightAddress);
  Wire.write(command);
  return Wire.endTransmission() == 0;
}

void updateLight(unsigned long now) {
  if (lightPending) {
    if (now - lightStartedAt < 200) return;
    lightPending = false;

    if (Wire.requestFrom(lightAddress, uint8_t{2}) == 2) {
      const uint16_t highByte = Wire.read();
      const uint16_t lowByte = Wire.read();
      lux = ((highByte << 8) | lowByte) / 1.2f;

      if (lux >= 50.0f) lightLedOn = true;
      else if (lux <= 30.0f) lightLedOn = false;
    } else {
      lux = -1.0f;
      lightAddress = 0;
      lightLedOn = false;
    }
  }

  if (now - lastLightRequest < 220) return;
  lastLightRequest = now;

  if (lightAddress == 0) {
    if (responds(0x23)) lightAddress = 0x23;
    else if (responds(0x5C)) lightAddress = 0x5C;
    else return;
  }

  lightPending = sendLightCommand(0x01) && sendLightCommand(0x20);

  if (lightPending) {
    lightStartedAt = millis();
  } else {
    lightAddress = 0;
    lux = -1.0f;
    lightLedOn = false;
  }
}

void updateDistance(unsigned long now) {
  if (!tofReady || now - lastDistanceRequest < 350) return;
  lastDistanceRequest = now;
  distanceMm = -1;
  distanceStatus = 255;

  if (responds(TOF_ADDRESS)) {
    VL53L0X_RangingMeasurementData_t reading{};
    reading.RangeStatus = 255;
    tof.rangingTest(&reading, false);
    distanceStatus = reading.RangeStatus;

    if (distanceStatus == 0 && reading.RangeMilliMeter > 0 &&
        reading.RangeMilliMeter < 8190) {
      distanceMm = reading.RangeMilliMeter;
    }
  }

  if (distanceMm < 0 || distanceMm >= 180) distanceLedOn = false;
  else if (distanceMm <= 150) distanceLedOn = true;
}

bool readApdsRegister(uint8_t reg, uint8_t *data, uint8_t count) {
  Wire.beginTransmission(APDS_ADDRESS);
  Wire.write(reg);

  if (Wire.endTransmission(false) != 0 ||
      Wire.requestFrom(APDS_ADDRESS, count) != count) {
    return false;
  }

  for (uint8_t i = 0; i < count; ++i) data[i] = Wire.read();
  return true;
}

void processGestureSample(const uint8_t *sample, unsigned long now) {
  const int up = sample[0];
  const int down = sample[1];
  const int left = sample[2];
  const int right = sample[3];

  if (up + down < 20 || left + right < 20) return;

  const int horizontal = 100 * (left - right) / (left + right);
  const int vertical = 100 * (up - down) / (up + down);

  if (!gesture.active || now - gesture.startedAt >= 200) {
    gesture.active = true;
    gesture.startedAt = now;
    gesture.horizontalMin = gesture.horizontalMax = horizontal;
    gesture.verticalMin = gesture.verticalMax = vertical;
    return;
  }

  if (horizontal < gesture.horizontalMin) gesture.horizontalMin = horizontal;
  if (horizontal > gesture.horizontalMax) gesture.horizontalMax = horizontal;
  if (vertical < gesture.verticalMin) gesture.verticalMin = vertical;
  if (vertical > gesture.verticalMax) gesture.verticalMax = vertical;

  if (gesture.horizontalMax - gesture.horizontalMin >= 15 ||
      gesture.verticalMax - gesture.verticalMin >= 15) {
    swipeSinceReport = true;
    gestureLedStartedAt = now;
    gestureLedOn = true;
    gesture.active = false;
  }
}

void updateGesture(unsigned long now) {
  if (gestureLedOn && now - gestureLedStartedAt >= 200) {
    gestureLedOn = false;
  }

  if (!apdsReady) return;

  uint8_t level = 0;
  if (!readApdsRegister(APDS_FIFO_LEVEL, &level, 1) || level == 0) return;

  const uint8_t samples = level > 4 ? 4 : level;
  uint8_t data[16];

  if (readApdsRegister(APDS_FIFO_DATA, data, samples * 4)) {
    for (uint8_t i = 0; i < samples; ++i) {
      processGestureSample(&data[i * 4], now);
    }
  }
}

void updateClimate(unsigned long now) {
  if (bmeAddress == 0 || now - lastClimateReading < 2000) return;
  lastClimateReading = now;

  if (!responds(bmeAddress)) {
    temperatureC = NAN;
    humidityPercent = NAN;
    return;
  }

  temperatureC = bme.readTemperature();
  humidityPercent = bme.readHumidity();
}

void reportReadings() {
  char lightText[24] = "unavailable";
  char distanceText[36] = "unavailable";
  char temperatureText[24] = "unavailable";
  char humidityText[24] = "unavailable";

  if (lux >= 0.0f) {
    snprintf(lightText, sizeof(lightText), "%.1f lux", lux);
  }

  if (distanceMm >= 0) {
    snprintf(distanceText, sizeof(distanceText), "%d mm (%.1f cm)",
             distanceMm, distanceMm / 10.0);
  } else if (tofReady && distanceStatus != 255) {
    snprintf(distanceText, sizeof(distanceText), "invalid (status %u)",
             static_cast<unsigned>(distanceStatus));
  }

  if (isfinite(temperatureC)) {
    snprintf(temperatureText, sizeof(temperatureText), "%.1f C", temperatureC);
  }

  if (isfinite(humidityPercent)) {
    snprintf(humidityText, sizeof(humidityText), "%.1f%%", humidityPercent);
  }

  const int gestureCode = !apdsReady ? -1 : (swipeSinceReport ? 1 : 0);
  const char *gestureText = gestureCode < 0 ? "unavailable"
                            : gestureCode == 1 ? "swipe" : "none";

  Serial.printf(
      "Light: %s | Distance: %s | Gesture: %s | Temp: %s | Humidity: %s\n",
      lightText, distanceText, gestureText, temperatureText, humidityText);

  panelSerial.printf("DATA,%d,%d,%d,%d,%d,%d\n",
                     lux >= 0.0f ? int(lroundf(lux * 10)) : MISSING,
                     distanceMm >= 0 ? distanceMm : MISSING,
                     isfinite(temperatureC)
                         ? int(lroundf(temperatureC * 10)) : MISSING,
                     isfinite(humidityPercent)
                         ? int(lroundf(humidityPercent * 10)) : MISSING,
                     gestureCode, servoReady ? (servoMoved ? 1 : 0) : -1);

  sendScreenState();
  swipeSinceReport = false;
}

// Numeric sensor values use JSON null when a measurement is unavailable.
void formatReading(char *buffer, size_t size, float value, int decimals) {
  if (isfinite(value)) {
    snprintf(buffer, size, "%.*f", decimals, static_cast<double>(value));
  } else {
    snprintf(buffer, size, "null");
  }
}

const char *jsonBool(bool value) {
  return value ? "true" : "false";
}

// Shared output state for the native CrowPanel interface.
void sendPanelState() {
  const unsigned flags =
      (automaticMode ? 1 : 0) |
      ((automaticMode ? distanceLedOn : BlueLed) ? 2 : 0) |
      ((automaticMode ? lightLedOn : ledSwitch) ? 4 : 0) |
      ((automaticMode ? gestureLedOn : RedLed) ? 8 : 0) |
      (ScreenOn ? 16 : 0) | (servoReady ? 32 : 0);
  char value[4];
  snprintf(value, sizeof(value), "%u", flags);
  dashboard.sendHeader("Cache-Control", "no-store");
  dashboard.send(200, "text/plain", value);
}

void sendDashboardState() {
  char light[24], distance[24], temperature[24], humidity[24];
  formatReading(light, sizeof(light), lux >= 0.0f ? lux : NAN, 1);
  formatReading(distance, sizeof(distance), distanceMm >= 0 ? distanceMm : NAN, 0);
  formatReading(temperature, sizeof(temperature), temperatureC, 1);
  formatReading(humidity, sizeof(humidity), humidityPercent, 1);
  const bool recentSwipe = gestureLedStartedAt != 0 && millis() - gestureLedStartedAt < 1500;
  const int servoCommand = servoMoved ? 1 : 0;

  char body[384];
  snprintf(body, sizeof(body),
           "{\"lux\":%s,\"distance\":%s,\"temperature\":%s,\"humidity\":%s,"
           "\"gesture\":%s,\"servo\":%s,\"automatic\":%s,\"blue\":%s,"
           "\"green\":%s,\"red\":%s,\"screen\":%s}",
           light, distance, temperature, humidity,
           apdsReady ? jsonBool(recentSwipe) : "null",
           servoReady ? (servoCommand ? "1" : "0") : "null",
           jsonBool(automaticMode), jsonBool(automaticMode ? distanceLedOn : BlueLed),
           jsonBool(automaticMode ? lightLedOn : ledSwitch),
           jsonBool(automaticMode ? gestureLedOn : RedLed), jsonBool(ScreenOn));
  dashboard.sendHeader("Cache-Control", "no-store");
  dashboard.send(200, "application/json", body);
}

void handleDashboardControl() {
  const String control = dashboard.arg("control");
  const String value = dashboard.arg("value");
  if (value != "0" && value != "1") {
    dashboard.send(400, "text/plain", "Expected value 0 or 1.");
    return;
  }
  const bool enabled = value == "1";

  if (control == "automatic") {
    automaticMode = enabled;
  } else if (control == "screen") {
    ScreenOn = enabled;
    sendScreenState();
  } else if (control == "servo" && enabled && servoReady) {
    // Reuse the physical button path so the UART servo and voice prompt still work.
    portENTER_CRITICAL(&buttonMux);
    buttonPending = true;
    portEXIT_CRITICAL(&buttonMux);
    updateServo();
  } else if (control == "blue" || control == "green" || control == "red") {
    if (automaticMode) {
      dashboard.send(409, "text/plain", "Turn off automatic mode first.");
      return;
    }
    if (control == "blue") BlueLed = enabled;
    if (control == "green") ledSwitch = enabled;
    if (control == "red") RedLed = enabled;
  } else {
    dashboard.send(400, "text/plain", "Unknown or unavailable control.");
    return;
  }

  applyLedOutputs();
  sendDashboardState();
}

// Sensor readings for the CrowPanel over Wi-Fi, in the same DATA line format as the UART link.
void sendPanelSensors() {
  char line[96];
  snprintf(line, sizeof(line), "DATA,%d,%d,%d,%d,%d,%d",
           lux >= 0.0f ? int(lroundf(lux * 10)) : MISSING,
           distanceMm >= 0 ? distanceMm : MISSING,
           isfinite(temperatureC) ? int(lroundf(temperatureC * 10)) : MISSING,
           isfinite(humidityPercent) ? int(lroundf(humidityPercent * 10)) : MISSING,
           !apdsReady ? -1 : (gestureLedStartedAt != 0 && millis() - gestureLedStartedAt < 1500 ? 1 : 0),
           servoReady ? (servoMoved ? 1 : 0) : -1);
  dashboard.sendHeader("Cache-Control", "no-store");
  dashboard.send(200, "text/plain", line);
}

void startDashboard() {
  // The FireBeetle hosts the network and web page directly.
  WiFi.mode(WIFI_AP);
  const IPAddress address(192, 168, 4, 1);
  if (!WiFi.softAPConfig(address, address, IPAddress(255, 255, 255, 0)) ||
      !WiFi.softAP(WIFI_NAME, WIFI_PASSWORD)) {
    Serial.println("GRWM Wi-Fi failed to start.");
    return;
  }
  dashboard.on("/", HTTP_GET, [] {
    dashboard.send_P(200, "text/html; charset=utf-8", dashboardStart,
                     dashboardEnd - dashboardStart);
  });
  dashboard.on("/api/state", HTTP_GET, sendDashboardState);
  dashboard.on("/api/panel", HTTP_GET, sendPanelState);
  dashboard.on("/api/panel-sensors", HTTP_GET, sendPanelSensors);
  dashboard.on("/api/control", HTTP_POST, handleDashboardControl);
  dashboard.begin();
  Serial.print("GRWM dashboard: http://");
  Serial.println(WiFi.softAPIP());
}

void setup() {
  Serial.begin(115200);
  panelSerial.begin(115200, SERIAL_8N1, -1, SCREEN_TX);

  for (int pin : LED_PINS) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }

  for (int flash = 0; flash < 2; ++flash) {
    for (int pin : LED_PINS) digitalWrite(pin, HIGH);
    delay(300);
    for (int pin : LED_PINS) digitalWrite(pin, LOW);
    delay(300);
  }

  setupServo();

  busReady = Wire.begin(SDA_PIN, SCL_PIN, uint32_t{100000});
  if (busReady) {
    apdsReady = apds.begin();
    if (apdsReady) {
      apds.enableProximity(true);
      apds.enableGesture(true);
    }

    tofReady = responds(TOF_ADDRESS) &&
               tof.begin(TOF_ADDRESS, false, &Wire,
                         Adafruit_VL53L0X::VL53L0X_SENSE_HIGH_ACCURACY);

    Serial.println(tofReady ? "VL53L0X ready before Wi-Fi."
                            : "VL53L0X initialization failed before Wi-Fi.");

    if (responds(0x77) && bme.begin(0x77, &Wire)) bmeAddress = 0x77;
    else if (responds(0x76) && bme.begin(0x76, &Wire)) bmeAddress = 0x76;

    if (bmeAddress) {
      Serial.printf("BME280 ready at 0x%02X\n",
                    static_cast<unsigned>(bmeAddress));
    } else {
      Serial.println("BME280 did not initialize at 0x77 or 0x76.");
    }
  } else {
    Serial.println("I2C bus failed to start.");
  }

  automaticMode = true;
  BlueLed = false;
  ledSwitch = false;
  RedLed = false;
  ScreenOn = true;
  startDashboard();
}

void loop() {
  updateServo();

  if (busReady) {
    updateLight(millis());
    updateDistance(millis());
    updateServo();
    updateGesture(millis());
    updateClimate(millis());
  }

  applyLedOutputs();

  static unsigned long lastReport = 0;
  if (millis() - lastReport >= 500) {
    lastReport = millis();
    reportReadings();
  }

  dashboard.handleClient();
  updateServo();

  delay(5);
}
