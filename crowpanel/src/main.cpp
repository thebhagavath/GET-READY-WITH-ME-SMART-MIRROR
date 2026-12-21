#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <stdlib.h>
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lgfx/v1/touch/Touch_GT911.hpp>
#include <driver/i2s.h>
#include <mbedtls/base64.h>
#include <stdio.h>
#include <string.h>

constexpr int MISSING = -9999;
constexpr int BACKLIGHT_PIN = 2;
constexpr int TOUCH_SDA_PIN = 19;
constexpr int TOUCH_SCL_PIN = 20;
constexpr uint8_t TOUCH_EXPANDER_ADDRESS = 0x18;
constexpr uint32_t TOUCH_I2C_HZ = 400000;
constexpr bool USE_WIRED_PANEL = false;  // Match the FireBeetle project.
constexpr i2s_port_t AUDIO_PORT = I2S_NUM_0;

static const char OPENING_CLIP[] =
  "KCgiIiIiIiIiIiKCiIiIiIiIiCKoIKcAlaLCsrKMNwiHJoJfWFbpK2KoqAgEAYRkhfuiAIoKEQAggVil/yIAygIECQiI"
  "VPyrSCCKEASIIGLF/yIQikoAJCLChfuLACAqFAAIIlP5ryCBIgIUAiJO4e8KACgABYCAesWvCwAoAhEAiroVv6oQiAAE"
  "AaK4Vvy6AKAAAQGI6FvpLwqASAAQiaiuFb+oBiJACAGiukvhrygQIoFAgLK6WOnrKIRgCBgg6q5I4a+KQQgIAgHIu6JU"
  "+qoKBSCIEAGy6yIE/roCRCCIAAHovioQ+uuKAQQIEhCi7qpEsr4rggEAQQQA6Lq6rPqqowgBEUFACKK667quiipAFAQE"
  "gCC6uqsuqihgABAEBACAqKurqoIAAggiIqKoqIiICAKCCCKKoiiKiCAIIiIoIiKKiIigICIKCgzDIGqnnSiieQqKJDTC"
  "qA0KbQyKpwiSp4k0KIp6moJpp4hoqml4DIohKqd4jCCa2qAYh4mMo4wqmhBhkCQZ8q6qIgERBJggFuD/KiJIBgEAAKpF"
  "+68oAEJQACAoeo2/igiIRAGEgKJ63LorIiBEASQgyjqJv6ogIhQFAACqr5PsqwoiEhUAAKC+rsD8qiIiUAWBIYiuqxq6"
  "r4KIWBEQAoC+qyqJvisiClERAADovq6aiOs6KhgUAQEg6O7qIqLrq4pQRAQAIai7qyqi/q6KRARBACDo7rooou67ikAR"
  "AQQIoru7KCL6rosYBBEAAKC7u4qI+q8rAgUBAQCi+q4qivq/iwJEBBAIoLqvKKL+u4pAREAAAuj6qgjgv6uKQQQEkICq"
  "rysJuO+KAhQEECCwuqsLkOi7KkAEAQQC4u66aIT4rgoQAQAQAOrvKlok7qtIAAkABoD6rqpWKfuoAIEAAAGg+7ooReq7"
  "AkACABEIjLuqSJS+owIAUBAAoLyrK4bh7igAYEQAAKjvq6IR7o4CAlAEAYL4ujqaoesigBAUhAmi+joqSa6OggAUhSEI"
  "6quLh+C6IiBQQQAC6O6reJiqi4IgFQEAIOu7yiToOooiFAUAAOq7qxym6jIiAhUAAKD7uioZ44ojilEAGYLirjqaKaou"
  "imYFBIYo66oOkriqqgpVBQAI+q6ucIijqjISBQEAoPu6KiaOoyoKFREQCKqv6wjCsiyjABEBAYjq66ogjvuqChQRAQCg"
  "6+6oqPquqkBFBBCCqLsuirrurigUQRAgoOq+qqirr6sIRUEAAKi+68qoquuiEEUEBIKyrqsqququKxAVEQCgrLuuoiou"
  "LgpFERAAor6uq6KKrjoaUUQQAqi7ri6qqKiqRBUFBACq+7qqqqiqilEVERAg4q7rqooqKgJURQQBgOjuuqqLKqoiURQR"
  "EAiou66rquqiIlFEBAEA4rrr6qqqqgJFBREAIaiuu67qKqoCEQUREAIo666rqioSRBAAAKiuuzqjIiABAAmIoqrKKCIK"
  "AgKAAIgoqqqqCoIAgAmIiKgoiiiiKCgigpiAiKAC";

static const char CLOSING_CLIP[] =
  "KGMIMuwkgqawmkiKCgGrJijAK5IQNpqYJYqssCo+KggEAVQBsq+rKgJQQURABOj/qgIQgUBAAAX6v6oQhgAEAIkE/r+I"
  "AAAQEABIxP+KAoAEGASSGOmvqhACAEQAAEf8rgIgCBARAqAVv44CIAIEAQB4wb8qkKAAAQCEaMW/CgCiEAEghGLlryOA"
  "iEAQgAA61buOkKAIAQCCqFS/LwCgIkEAKOJY+bsYAopAAICKrhX/KhCgIgSBiKprxbsLQKAiQACo7krl6woEgIoQAei6"
  "KpW+KwaBqAIEwLqqVLqvQgQiikAA6rtCgL+rBAEiCkCAvqsQqP+qBAGAggEk7q4A4O+uAAWAIAAEuq8Kgv+rCkQQIBBA"
  "gvqqqr+7KkBEABAAJOq6ruu6LgJEEBAAgKiv67quK4oEQQQQgCC6uuuuq6oiQUEQBAKIrruu6ooCBkEAAQKouqvrsqiI"
  "YAJhmCSYICoqiyrDiAICgoCIjSiMiIgIKCCKyYgoI6KYCCeCoCAjjDIioggnAtiJaIOMyIKcCNoppjAopg03iCKCiJwm"
  "2qAISoOJwrLMCINJhpigdFgBvr8iQIAkAAEpq2oVvq8KBISABISwumqV+qsCQQgiEAD4umoB+j8iAYIIAAGq72oB/q5I"
  "ACAYAAC6r2oF+y4CgQgYQIKquzIF+6pAgAIRgKCsvjJB+4oAIWIQICLq7jIBvw4SIgIRiIjornOJuwoAoFABIIL6unqJ"
  "u4qEoEQBAoKsr2rJrosAAlSBIID6zmLCrqKAYEUACKD6q07CrqMgAhUBgonqrkrC68ogAkWQAILsukyiu6KACFUAgID6"
  "q2rSuosgIkUEIAmqr3qauqqgCEURgADi66oN46qoKFAVACGo7q54iqqqIlAVEICA7rqqKa67qghFQQAkqLqryrjuqioU"
  "BQGEILruqIrr7opCFASEAMrqqrq6rysKFBEECKC6u6qqu+sqGEUQAICq77qoquuqClERAQCI7u6Kquqqq0JFFEAIoruu"
  "qorqqqpUVAQEgriuq46qLK4oUFEQkIDqrqs6qqiiQlERAYGguruuoiqKKhJVRBAAiO7uqrqoqChARREBhCCu67qqyqKi"
  "QFFEEACI6ruurqqqKEYUEQEQgsqu66quiioQURABBILorrvqoiIQBAGEgKirqyuqiAmAgIAIIoqIIiKCCIqIoqCgIKKI"
  "ICIiIqKIIIIgIooiioiIiAA=";

class CrowPanelDisplay : public lgfx::LGFX_Device {
  lgfx::Bus_RGB bus;
  lgfx::Panel_RGB panel;
  lgfx::Touch_GT911 touch;

public:
  CrowPanelDisplay() {
    auto geometry = panel.config();
    geometry.memory_width = geometry.panel_width = 800;
    geometry.memory_height = geometry.panel_height = 480;
    geometry.offset_x = geometry.offset_y = 0;
    panel.config(geometry);

    auto detail = panel.config_detail();
    detail.use_psram = 1;
    panel.config_detail(detail);

    auto config = bus.config();
    config.panel = &panel;
    config.pin_d0 = 15;
    config.pin_d1 = 7;
    config.pin_d2 = 6;
    config.pin_d3 = 5;
    config.pin_d4 = 4;
    config.pin_d5 = 9;
    config.pin_d6 = 46;
    config.pin_d7 = 3;
    config.pin_d8 = 8;
    config.pin_d9 = 16;
    config.pin_d10 = 1;
    config.pin_d11 = 14;
    config.pin_d12 = 21;
    config.pin_d13 = 47;
    config.pin_d14 = 48;
    config.pin_d15 = 45;
    config.pin_henable = 41;
    config.pin_vsync = 40;
    config.pin_hsync = 39;
    config.pin_pclk = 0;
    config.freq_write = 15000000;
    config.hsync_polarity = 0;
    config.hsync_front_porch = 40;
    config.hsync_pulse_width = 48;
    config.hsync_back_porch = 40;
    config.vsync_polarity = 0;
    config.vsync_front_porch = 1;
    config.vsync_pulse_width = 31;
    config.vsync_back_porch = 13;
    config.pclk_active_neg = 1;
    config.de_idle_high = 0;
    config.pclk_idle_high = 0;

    bus.config(config);
    panel.setBus(&bus);

    auto touchConfig = touch.config();
    touchConfig.x_min = touchConfig.y_min = 0;
    touchConfig.x_max = 799;
    touchConfig.y_max = 479;
    touchConfig.pin_sda = TOUCH_SDA_PIN;
    touchConfig.pin_scl = TOUCH_SCL_PIN;
    touchConfig.pin_int = touchConfig.pin_rst = -1;
    touchConfig.i2c_port = 0;
    touchConfig.freq = TOUCH_I2C_HZ;
    touchConfig.bus_shared = false;
    touch.config(touchConfig);
    panel.setTouch(&touch);
    setPanel(&panel);
  }
};

CrowPanelDisplay lcd;
HardwareSerial fireBeetleSerial(1);

int readTouchExpander(uint8_t reg) {
  Wire.beginTransmission(TOUCH_EXPANDER_ADDRESS);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom(TOUCH_EXPANDER_ADDRESS, uint8_t{1}) != 1) return -1;
  return Wire.read();
}

bool writeTouchExpander(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(TOUCH_EXPANDER_ADDRESS);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

void resetTouchController() {
  // CrowPanel 7-inch V3.0 uses PCA9557 IO0 for reset and IO1 for address selection.
  // Earlier revisions can initialize directly when the expander is absent.
  constexpr uint8_t outputRegister = 0x01;
  constexpr uint8_t directionRegister = 0x03;
  constexpr uint8_t resetBit = 0x01;
  constexpr uint8_t interruptBit = 0x02;
  constexpr uint8_t touchBits = resetBit | interruptBit;
  if (!Wire.begin(TOUCH_SDA_PIN, TOUCH_SCL_PIN, TOUCH_I2C_HZ)) return;
  const int output = readTouchExpander(outputRegister);
  const int direction = readTouchExpander(directionRegister);
  if (output >= 0 && direction >= 0) {
    const uint8_t heldLow = static_cast<uint8_t>(output) & ~touchBits;
    const uint8_t driveTouch = static_cast<uint8_t>(direction) & ~touchBits;
    if (writeTouchExpander(outputRegister, heldLow) &&
        writeTouchExpander(directionRegister, driveTouch)) {
      delay(20);
      const bool raisedReset = writeTouchExpander(outputRegister, heldLow | resetBit);
      delay(100);
      const bool releasedInterrupt = writeTouchExpander(directionRegister, driveTouch | interruptBit);
      Serial.println(raisedReset && releasedInterrupt ? "Touch expander reset complete." : "Touch expander reset failed.");
    }
  }
  Wire.end();  // LovyanGFX takes ownership of I2C after the reset.
}
constexpr char WIFI_NAME[] = "GRWM-Wardrobe";
constexpr char WIFI_PASSWORD[] = "CHANGE_ME_2026";  // Must match firebeetle/src/main.cpp
constexpr char FIREBEETLE_URL[] = "http://192.168.4.1";
bool panelOnline = false;
unsigned outputFlags = 0;
unsigned long lastPanelPoll = 0;

struct Control {
  const char *label;
  const char *command;
  int x;
  int y;
  unsigned mask;
  uint16_t dot;
  bool manualLed;
};

constexpr Control controls[] = {
    {"Automatic LED mode", "automatic", 30, 319, 1, 0, false},
    {"Blue LED", "blue", 30, 365, 2, 0x247F, true},
    {"Green LED", "green", 30, 411, 4, 0x1C89, true},
    {"Red LED", "red", 405, 319, 8, 0xD9C9, true},
    {"CrowPanel backlight", "screen", 405, 365, 16, 0, false},
    {"Toggle servo", "servo", 405, 411, 32, 0, false},
};
constexpr int CONTROL_W = 365;
constexpr int CONTROL_H = 40;

struct Dashboard {
  int lux10 = MISSING;
  int distanceMm = MISSING;
  int temperature10 = MISSING;
  int humidity10 = MISSING;
  int gesture = -1;
  int servo = -1;
};

Dashboard readings;
bool connected = false;
bool screenVisible = true;
bool wardrobeView = false;
bool audioReady = false;
unsigned long lastDataAt = 0;
unsigned long lastUartDataAt = 0;
bool receivedUartData = false;
const char *audioStatus = "Audio starting";

bool setupAudio() {
  i2s_config_t audio{};
  audio.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX);
  audio.sample_rate = 16000;
  audio.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  audio.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  audio.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  audio.dma_buf_count = 4;
  audio.dma_buf_len = 128;
  audio.tx_desc_auto_clear = true;

  if (i2s_driver_install(AUDIO_PORT, &audio, 0, nullptr) != ESP_OK) {
    return false;
  }

  i2s_pin_config_t pins{};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = 42;
  pins.ws_io_num = 18;
  pins.data_out_num = 17;
  pins.data_in_num = I2S_PIN_NO_CHANGE;

  if (i2s_set_pin(AUDIO_PORT, &pins) != ESP_OK) {
    i2s_driver_uninstall(AUDIO_PORT);
    return false;
  }

  i2s_zero_dma_buffer(AUDIO_PORT);
  return true;
}

bool writeAudio(const int16_t *samples, size_t sampleCount) {
  const size_t bytes = sampleCount * sizeof(int16_t);
  size_t written = 0;
  return i2s_write(AUDIO_PORT, samples, bytes, &written,
                   pdMS_TO_TICKS(200)) == ESP_OK && written == bytes;
}

bool playVoice(const char *clip, size_t frameCount) {
  static uint8_t packed[1200];
  size_t packedLength = 0;

  if (mbedtls_base64_decode(
          packed, sizeof(packed), &packedLength,
          reinterpret_cast<const unsigned char *>(clip), strlen(clip)) != 0 ||
      packedLength * 4 < frameCount) {
    return false;
  }

  int prediction = 0;
  int step = 128;
  int16_t samples[256];
  size_t used = 0;

  for (size_t i = 0; i < frameCount; ++i) {
    const uint8_t code = (packed[i / 4] >> (2 * (i % 4))) & 3;
    const int magnitude = (code & 1) ? step * 3 / 2 : step / 2;

    prediction += (code & 2) ? -magnitude : magnitude;
    prediction = constrain(prediction, -16384, 16383);
    step = constrain((step * ((code & 1) ? 358 : 230)) >> 8, 32, 8192);

    for (int copy = 0; copy < 4; ++copy) {
      samples[used++] = static_cast<int16_t>(prediction);
    }

    if (used == 256) {
      if (!writeAudio(samples, used)) return false;
      used = 0;
    }
  }

  return used == 0 || writeAudio(samples, used);
}

void sayServoCommand(bool opening) {
  if (!audioReady) return;

  const bool sent = opening ? playVoice(OPENING_CLIP, 4533)
                            : playVoice(CLOSING_CLIP, 3653);

  audioStatus = !sent ? "Voice playback failed"
                      : opening ? "Voice sent: Opening" : "Voice sent: Closing";
}

// Paint the glass-inspired UI directly to the RGB panel with LovyanGFX.
// The browser uses the same names and controls, with CSS supplying its blur.
constexpr uint16_t PAGE = 0xE7BF;
constexpr uint16_t PANEL = 0xF75F;
constexpr uint16_t TILE = 0xF7BF;
constexpr uint16_t BORDER = 0xBEDC;
constexpr uint16_t PLUM = 0x19CA;
constexpr uint16_t PURPLE = 0x2B2F;
constexpr uint16_t LAVENDER = 0xD73F;
constexpr uint16_t DISABLED_TEXT_COLOR = 0x8413;

void card(int x, int y, int w, int h, uint16_t fill) {
  lcd.fillRoundRect(x, y, w, h, 11, fill);
  lcd.drawRoundRect(x, y, w, h, 11, BORDER);
}

void drawMetric(int x, int y, const char *label, const char *value) {
  card(x, y, 244, 63, TILE);
  lcd.setTextColor(PLUM, TILE);
  lcd.setTextSize(2);
  lcd.setCursor(x + 13, y + 9);
  lcd.print(label);
  lcd.setTextColor(PURPLE, TILE);
  lcd.setTextSize(3);
  lcd.setCursor(x + 13, y + 34);
  lcd.print(value);
}

void formatMetric(char *buf, size_t length, int value, const char *units, bool tenths) {
  if (!connected || value == MISSING) snprintf(buf, length, "--");
  else if (tenths) snprintf(buf, length, "%.1f %s", value / 10.0, units);
  else snprintf(buf, length, "%d %s", value, units);
}

bool controlEnabled(const Control &control) {
  if (!panelOnline) return false;
  if (control.manualLed) return (outputFlags & 1) == 0;
  if (control.mask == 32) return (outputFlags & 32) != 0;
  return true;
}

void drawControls() {
  card(18, 277, 764, 181, PANEL);
  lcd.setTextSize(2);
  lcd.setTextColor(PLUM, PANEL);
  lcd.setCursor(30, 290);
  lcd.print("Wardrobe controls");

  for (const Control &control : controls) {
    const bool enabled = controlEnabled(control);
    const bool servo = control.mask == 32;
    const int x = control.x;
    const int y = control.y;
    const uint16_t fill = servo && enabled ? LAVENDER : TILE;
    card(x, y, CONTROL_W, CONTROL_H, fill);
    if (control.dot) lcd.fillCircle(x + 17, y + 20, 5, control.dot);
    lcd.setTextColor(enabled ? PLUM : DISABLED_TEXT_COLOR, fill);
    lcd.setCursor(x + (control.dot ? 31 : 13), y + 12);
    lcd.print(control.label);
    if (servo) continue;
    const bool active = outputFlags & control.mask;
    const int pill = x + CONTROL_W - 64;
    const uint16_t pillColor = active && enabled ? PURPLE : BORDER;
    lcd.fillRoundRect(pill, y + 8, 53, 24, 12, pillColor);
    lcd.setTextSize(1);
    lcd.setTextColor(active && enabled ? TFT_WHITE : PLUM, pillColor);
    lcd.setCursor(pill + (active ? 9 : 14), y + 16);
    lcd.print(panelOnline ? (active ? "ON" : "OFF") : "--");
    lcd.setTextSize(2);
  }
}

void drawDashboard() {
  if (!screenVisible) return;
  lcd.startWrite();
  lcd.fillScreen(PAGE);
  lcd.setTextColor(PLUM, PAGE);
  lcd.setTextSize(4);
  lcd.setCursor(20, 16);
  lcd.print("GRWM");
  const uint16_t wardrobeFill = wardrobeView ? LAVENDER : TILE;
  const uint16_t sensorFill = wardrobeView ? TILE : LAVENDER;
  card(480, 12, 146, 46, wardrobeFill);
  card(636, 12, 146, 46, sensorFill);
  lcd.setTextSize(2);
  lcd.setTextColor(PLUM, wardrobeFill);
  lcd.setCursor(505, 28);
  lcd.print("Wardrobe");
  lcd.setTextColor(PLUM, sensorFill);
  lcd.setCursor(665, 28);
  lcd.print("Sensors");
  lcd.fillCircle(24, 70, 5, connected ? 0x148A : 0xB440);
  lcd.setTextSize(2);
  lcd.setTextColor(PLUM, PAGE);
  lcd.setCursor(37, 63);
  lcd.print(connected ? "FireBeetle data received" : "Waiting for FireBeetle data");
  if (wardrobeView) {
    card(20, 114, 760, 216, TILE);
    lcd.setTextColor(PLUM, TILE);
    lcd.setTextSize(3);
    lcd.setCursor(45, 145);
    lcd.print("RFID setup pending");
    lcd.setTextSize(2);
    lcd.setCursor(45, 190);
    lcd.print("Clothing scans require the RFID reader setup.");
    lcd.setCursor(45, 224);
    lcd.print("Tap Sensors to see your live board readings.");
    lcd.endWrite();
    return;
  }
  lcd.setCursor(20, 104);
  lcd.print("Live readings");

  char value[24];
  formatMetric(value, sizeof(value), readings.lux10, "lux", true);
  drawMetric(20, 128, "Ambient light", value);
  formatMetric(value, sizeof(value), readings.distanceMm, "mm", false);
  drawMetric(278, 128, "Distance", value);
  formatMetric(value, sizeof(value), readings.temperature10, "C", true);
  drawMetric(536, 128, "Temperature", value);
  formatMetric(value, sizeof(value), readings.humidity10, "%", true);
  drawMetric(20, 201, "Humidity", value);
  drawMetric(278, 201, "Gesture", !connected || readings.gesture < 0 ? "--"
      : readings.gesture ? "Swipe" : "No swipe");
  drawMetric(536, 201, "Servo command", !connected || readings.servo < 0 ? "--"
      : readings.servo ? "Move" : "Return");
  drawControls();
  lcd.endWrite();
}

// Browser and touchscreen commands use the same FireBeetle HTTP endpoint.
bool panelRequest(const char *path, const String &form, String &body) {
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(300);
  http.setTimeout(350);
  if (!http.begin(client, String(FIREBEETLE_URL) + path)) return false;
  int status;
  if (form.length()) {
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    status = http.POST(form);
  } else {
    status = http.GET();
  }
  if (status == 200 && !form.length()) body = http.getString();
  http.end();
  return status == 200;
}

void setScreenVisible(bool visible);

void updatePanelState() {
  String body;
  const bool previousOnline = panelOnline;
  const unsigned previousFlags = outputFlags;
  panelOnline = panelRequest("/api/panel", "", body);
  if (panelOnline) {
    char *end = nullptr;
    const char *data = body.c_str();
    const unsigned long flags = strtoul(data, &end, 10);
    panelOnline = end != data && *end == '\0' && flags <= 63;
    if (panelOnline) outputFlags = flags;
  }
  if (panelOnline) setScreenVisible((outputFlags & 16) != 0);
  if (panelOnline != previousOnline || outputFlags != previousFlags) drawDashboard();
}

void updateTouch() {
  static bool wasTouched = false;
  static unsigned long lastTouch = 0;
  const unsigned long now = millis();
  if (now - lastTouch < 30) return;
  lastTouch = now;
  int32_t x = 0;
  int32_t y = 0;
  const bool touched = lcd.getTouch(&x, &y) && x >= 0 && x < 800 && y >= 0 && y < 480;
  const bool pressed = touched && !wasTouched;
  wasTouched = touched;
  if (!pressed || !screenVisible) return;
  Serial.printf("Touch x=%ld y=%ld\n", static_cast<long>(x), static_cast<long>(y));
  if (y >= 12 && y < 58) {
    const bool tappedWardrobe = x >= 480 && x < 626;
    const bool tappedSensors = x >= 636 && x < 782;
    if (tappedWardrobe || tappedSensors) {
      wardrobeView = tappedWardrobe;
      drawDashboard();
      return;
    }
  }
  if (wardrobeView) return;
  for (const Control &control : controls) {
    if (x < control.x || x >= control.x + CONTROL_W ||
        y < control.y || y >= control.y + CONTROL_H || !controlEnabled(control)) {
      continue;
    }
    const bool enable = control.mask == 32 || !(outputFlags & control.mask);
    String ignored;
    panelRequest("/api/control",
                 String("control=") + control.command + "&value=" + (enable ? "1" : "0"),
                 ignored);
    lastPanelPoll = millis();
    updatePanelState();
    break;
  }
}

void setScreenVisible(bool visible) {
  if (screenVisible == visible) return;

  screenVisible = visible;
  if (screenVisible) {
    drawDashboard();
    digitalWrite(BACKLIGHT_PIN, HIGH);
  } else {
    digitalWrite(BACKLIGHT_PIN, LOW);
  }
}

void handleMessage(const char *line) {
  int command;

  if (sscanf(line, "SCREEN,%d", &command) == 1) {
    if (command == 0 || command == 1) {
      setScreenVisible(command == 1);
    }
    return;
  }

  if (sscanf(line, "SERVO,%d", &command) == 1) {
    if (command == 0 || command == 1) {
      connected = true;
      lastDataAt = millis();
      readings.servo = command;
      sayServoCommand(command == 1);
      drawDashboard();
    }
    return;
  }

  Dashboard next;
  if (sscanf(line, "DATA,%d,%d,%d,%d,%d,%d",
             &next.lux10, &next.distanceMm, &next.temperature10,
             &next.humidity10, &next.gesture, &next.servo) != 6) {
    return;
  }

  const bool changed = !connected ||
      next.lux10 != readings.lux10 ||
      next.distanceMm != readings.distanceMm ||
      next.temperature10 != readings.temperature10 ||
      next.humidity10 != readings.humidity10 ||
      next.gesture != readings.gesture ||
      next.servo != readings.servo;

  connected = true;
  lastDataAt = millis();
  readings = next;

  if (changed) drawDashboard();
}

void setup() {
  Serial.begin(115200);
  pinMode(BACKLIGHT_PIN, OUTPUT);
  digitalWrite(BACKLIGHT_PIN, LOW);

  resetTouchController();
  lcd.init();
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);

  if (USE_WIRED_PANEL) {
    fireBeetleSerial.begin(115200, SERIAL_8N1, 38, 43);
    fireBeetleSerial.setTimeout(25);
  }

  audioReady = setupAudio();
  audioStatus = audioReady ? "Audio ready" : "Audio initialization failed";
  drawDashboard();
  digitalWrite(BACKLIGHT_PIN, HIGH);

  if (audioReady) {
    sayServoCommand(true);
    drawDashboard();
  }
}

void loop() {
  if (USE_WIRED_PANEL && fireBeetleSerial.available()) {
    char line[96];
    const size_t length =
        fireBeetleSerial.readBytesUntil('\n', line, sizeof(line) - 1);
    line[length] = '\0';
    if (strncmp(line, "DATA,", 5) == 0) {
      receivedUartData = true;
      lastUartDataAt = millis();
    }
    handleMessage(line);
  }

  if (connected && millis() - lastDataAt > 3000) {
    connected = false;
    drawDashboard();
  }

  const unsigned long now = millis();
  if (now - lastPanelPoll >= 700) {
    lastPanelPoll = now;
    updatePanelState();
    if (panelOnline && (!receivedUartData || now - lastUartDataAt > 1500)) {
      String body;
      if (panelRequest("/api/panel-sensors", "", body)) {
        const int previousServo = readings.servo;
        handleMessage(body.c_str());
        if (previousServo >= 0 && readings.servo >= 0 && readings.servo != previousServo) {
          sayServoCommand(readings.servo == 1);
        }
      }
    }
  }
  updateTouch();
  delay(5);
}
