#include <MCUFRIEND_kbv.h>
#include <TouchScreen.h>
#include <AccelStepper.h>
MCUFRIEND_kbv tft;
// Resistive-touch pins on the Elegoo 2.8-inch TFT shield.
const int XP = 8;
const int XM = A2;
const int YP = A3;
const int YM = 9;
const int TOUCH_RESISTANCE = 300;
TouchScreen touchScreen(XP, YP, XM, YM, TOUCH_RESISTANCE);

AccelStepper stepper(AccelStepper::FULL4WIRE, 23, 27, 25, 29);

const long activePosition = 2048;
const long homePosition = 0;
const uint8_t BUZZER_PIN = 31;
const uint8_t VICTORY_BEEP_COUNT = 3;
const uint16_t VICTORY_BEEP_MS = 180;
const uint16_t VICTORY_GAP_MS = 100;
// Measured with MCUFRIEND_kbv's TouchScreen_Calibr_native example.
const int TS_LEFT = 917;
const int TS_RIGHT = 121;
const int TS_TOP = 68;
const int TS_BOTTOM = 904;
const int MIN_PRESSURE = 10;
const int MAX_PRESSURE = 1000;
const uint16_t COLOR_WHITE = 0xFFFF;
const uint16_t COLOR_BLACK = 0x0000;
const uint16_t COLOR_BUTTON = 0xD6BA;
const uint16_t COLOR_POWER = 0xD6BA;
struct Button {
  int16_t x;
  int16_t y;
  int16_t width;
  int16_t height;
  uint32_t secondsToAdd;
  const char *label;
};
const int16_t START_X = 32;
const int16_t START_Y = 232;
const int16_t START_WIDTH = 176;
const int16_t START_HEIGHT = 42;
Button buttons[] = {
  { 32, 118, 82, 44,   60, "+1 Min"  },
  {126, 118, 82, 44,  600, "+10 Min" },
  { 32, 171, 82, 44, 1800, "+30 Min" },
  {126, 171, 82, 44, 3600, "+1 Hr"   }
};
uint32_t remainingSeconds = 0;
bool countdownActive = false;
uint32_t lastCountdownMillis = 0;
bool completionMessageActive = false;
uint32_t completionMessageStartMillis = 0;
bool victorySoundActive = false;
bool victorySoundInGap = false;
uint16_t victorySoundNote = 0;
uint32_t victorySoundPhaseStartMillis = 0;
bool touchArmed = true;
uint32_t lastTouchMillis = 0;

void drawCenteredText(const char *text, int16_t centerX, int16_t centerY,
                      uint8_t textSize, uint16_t color) {
  int16_t x1;
  int16_t y1;
  uint16_t textWidth;
  uint16_t textHeight;
  tft.setTextSize(textSize);
  tft.setTextColor(color);
  tft.getTextBounds(text, 0, 0, &x1, &y1, &textWidth, &textHeight);
  tft.setCursor(centerX - textWidth / 2 - x1,
                centerY - textHeight / 2 - y1);
  tft.print(text);
}
void drawPowerButton() {
  const int16_t centerX = tft.width() - 34;
  const int16_t centerY = 35;
  tft.fillCircle(centerX, centerY, 20, COLOR_POWER);
  tft.drawCircle(centerX, centerY, 20, COLOR_POWER);
  tft.drawCircle(centerX, centerY + 1, 8, COLOR_BLACK);
  tft.fillRect(centerX - 10, centerY - 12, 20, 10, COLOR_POWER);
  tft.drawLine(centerX, centerY - 14, centerX, centerY - 2, COLOR_BLACK);
}
void drawButton(const Button &button) {
  tft.fillRoundRect(button.x, button.y, button.width, button.height,
                    4, COLOR_BUTTON);
  drawCenteredText(button.label, button.x + button.width / 2,
                   button.y + button.height / 2, 1, COLOR_BLACK);
}
void drawTimer() {
  char displayText[16];
  const char *textToDraw;
  if (completionMessageActive) {
    textToDraw = "\\\\^o^/";
  } else {
    uint32_t minutes = remainingSeconds / 60;
    uint8_t seconds = remainingSeconds % 60;
    snprintf(displayText, sizeof(displayText), "%lu:%02u",
             (unsigned long)minutes, seconds);
    textToDraw = displayText;
  }
  tft.fillRect(12, 59, tft.width() - 24, 39, COLOR_WHITE);
  drawCenteredText(textToDraw, tft.width() / 2, 78, 4, COLOR_BLACK);
}
void drawStartButton() {
  tft.fillRoundRect(START_X, START_Y, START_WIDTH, START_HEIGHT,
                    4, COLOR_BUTTON);
  drawCenteredText(countdownActive ? "RUNNING" : "START",
                   START_X + START_WIDTH / 2,
                   START_Y + START_HEIGHT / 2, 2, COLOR_BLACK);
}
void drawScreen() {
  tft.fillScreen(COLOR_WHITE);
  drawPowerButton();
  drawTimer();
  drawCenteredText("Set Timer", tft.width() / 2, 105, 1, COLOR_BLACK);
  for (uint8_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
    drawButton(buttons[i]);
  }
  drawStartButton();
}

void stopVictorySound() {
  victorySoundActive = false;
  victorySoundInGap = false;
  digitalWrite(BUZZER_PIN, LOW);
}

void startVictorySound(uint32_t now) {
  victorySoundActive = true;
  victorySoundInGap = false;
  victorySoundNote = 0;
  victorySoundPhaseStartMillis = now;
  digitalWrite(BUZZER_PIN, HIGH);
}

void updateVictorySound(uint32_t now) {
  if (!victorySoundActive) {
    return;
  }

  uint16_t phaseDuration =
      victorySoundInGap ? VICTORY_GAP_MS : VICTORY_BEEP_MS;
  if (now - victorySoundPhaseStartMillis < phaseDuration) {
    return;
  }

  victorySoundPhaseStartMillis = now;
  if (!victorySoundInGap) {
    digitalWrite(BUZZER_PIN, LOW);
    victorySoundInGap = true;
    return;
  }

  ++victorySoundNote;
  if (victorySoundNote >= VICTORY_BEEP_COUNT) {
    stopVictorySound();
    return;
  }

  victorySoundInGap = false;
  digitalWrite(BUZZER_PIN, HIGH);
}

void updateCountdown(uint32_t now) {
  if (completionMessageActive) {
    if (now - completionMessageStartMillis >= 3000UL) {
      completionMessageActive = false;
      drawTimer();
    }
    return;
  }
  if (!countdownActive) {
    return;
  }
  uint32_t elapsedSeconds = (now - lastCountdownMillis) / 1000UL;
  if (elapsedSeconds == 0) {
    return;
  }
  lastCountdownMillis += elapsedSeconds * 1000UL;
  if (elapsedSeconds >= remainingSeconds) {
    remainingSeconds = 0;
    countdownActive = false;
    completionMessageActive = true;
    completionMessageStartMillis = now;
    startVictorySound(now);
    drawStartButton();
  } else {
    remainingSeconds -= elapsedSeconds;
  }
  drawTimer();
}
void restoreDisplayPins() {
  // The touchscreen shares shield pins with the TFT's control interface.
  pinMode(XM, OUTPUT);
  pinMode(YP, OUTPUT);
}
void clearTimer() {
  remainingSeconds = 0;
  countdownActive = false;
  completionMessageActive = false;
  stopVictorySound();
  lastCountdownMillis = millis();
  drawTimer();
  drawStartButton();
}
void handleTouch(int16_t x, int16_t y) {
  const int16_t powerX = tft.width() - 34;
  const int16_t powerY = 35;
  if (x >= powerX - 32 && x < tft.width() &&
      y >= powerY - 30 && y <= powerY + 30) {
    clearTimer();
    return;
  }
  if (x >= START_X && x < START_X + START_WIDTH &&
      y >= START_Y && y < START_Y + START_HEIGHT) {
    if (!countdownActive && remainingSeconds > 0) {
      countdownActive = true;
      lastCountdownMillis = millis();
      drawStartButton();
    }
    return;
  }
  for (uint8_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
    const Button &button = buttons[i];
    if (x >= button.x && x < button.x + button.width &&
        y >= button.y && y < button.y + button.height) {
      completionMessageActive = false;
      stopVictorySound();
      remainingSeconds += button.secondsToAdd;
      drawTimer();
      return;
    }
  }
}
void setup() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  stepper.setMaxSpeed (550.0);
  stepper.setAcceleration(1200.0);
  stepper.setCurrentPosition(0);
  uint16_t identifier = tft.readID();
  if (identifier == 0xD3D3 || identifier == 0xFFFF) {
    identifier = 0x9341;
  }
  tft.begin(identifier);
  tft.setRotation(0);
  drawScreen();
}
void loop() {
  uint32_t now = millis();
  stepper.moveTo(activePosition);
  if (stepper.distanceToGo() != 0) {
    stepper.enableOutputs();
    stepper.run();
  }
  else {
    stepper.disableOutputs();
  }
  updateCountdown(now);
  updateVictorySound(now);
  TSPoint point = touchScreen.getPoint();
  restoreDisplayPins();
  bool isTouched = point.z > MIN_PRESSURE && point.z < MAX_PRESSURE;
  if (!isTouched) {
    touchArmed = true;
    return;
  }
  now = millis();
  if (!touchArmed || now - lastTouchMillis < 180) {
    return;
  }
  touchArmed = false;
  lastTouchMillis = now;
  int16_t x = map(point.x, TS_LEFT, TS_RIGHT, 0, tft.width());
  int16_t y = map(point.y, TS_TOP, TS_BOTTOM, 0, tft.height());
  x = constrain(x, 0, tft.width() - 1);
  y = constrain(y, 0, tft.height() - 1);
  handleTouch(x, y);
}