#include <MCUFRIEND_kbv.h>
#include <TouchScreen.h>

MCUFRIEND_kbv tft;

// Resistive-touch pins on the Elegoo 2.8-inch TFT shield.
const int XP = 8;
const int XM = A2;
const int YP = A3;
const int YM = 9;
const int TOUCH_RESISTANCE = 300;
TouchScreen touchScreen(XP, YP, XM, YM, TOUCH_RESISTANCE);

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

const uint8_t STEPPER_PINS[4] = { 23, 25, 27, 29 };
const uint8_t HALF_STEP_SEQUENCE[8][4] = {
  { 1, 0, 0, 0 },
  { 1, 1, 0, 0 },
  { 0, 1, 0, 0 },
  { 0, 1, 1, 0 },
  { 0, 0, 1, 0 },
  { 0, 0, 1, 1 },
  { 0, 0, 0, 1 },
  { 1, 0, 0, 1 }
};
const uint16_t MOTOR_STEP_INTERVAL_MS = 4;
const uint16_t SHAKE_STEPS_PER_SWING = 200;
const uint8_t SHAKE_SWINGS = 4;
const uint32_t COMPLETION_MESSAGE_DURATION_MS = 3000UL;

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
enum MotorMotion { MOTOR_IDLE, MOTOR_SHAKE, MOTOR_SPIN };
MotorMotion motorMotion = MOTOR_IDLE;
uint8_t motorPhase = 0;
int8_t motorDirection = 1;
uint16_t shakeStepsRemaining = 0;
uint8_t shakeSwingsRemaining = 0;
uint32_t lastMotorStepMillis = 0;
uint32_t motorMotionStartMillis = 0;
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

void stopStepper() {
  motorMotion = MOTOR_IDLE;
  for (uint8_t i = 0; i < 4; ++i) {
    digitalWrite(STEPPER_PINS[i], LOW);
  }
}

void startStepperShake(uint32_t now) {
  motorMotion = MOTOR_SHAKE;
  motorDirection = 1;
  shakeStepsRemaining = SHAKE_STEPS_PER_SWING;
  shakeSwingsRemaining = SHAKE_SWINGS;
  lastMotorStepMillis = now - MOTOR_STEP_INTERVAL_MS;
}

void startStepperSpin(uint32_t now) {
  motorMotion = MOTOR_SPIN;
  motorDirection = 1;
  motorMotionStartMillis = now;
  lastMotorStepMillis = now - MOTOR_STEP_INTERVAL_MS;
}

void writeMotorPhase() {
  for (uint8_t i = 0; i < 4; ++i) {
    digitalWrite(STEPPER_PINS[i], HALF_STEP_SEQUENCE[motorPhase][i] ? HIGH : LOW);
  }
}

void updateStepper(uint32_t now) {
  if (motorMotion == MOTOR_IDLE) {
    return;
  }

  if (motorMotion == MOTOR_SPIN &&
      now - motorMotionStartMillis >= COMPLETION_MESSAGE_DURATION_MS) {
    stopStepper();
    return;
  }

  if (now - lastMotorStepMillis < MOTOR_STEP_INTERVAL_MS) {
    return;
  }

  lastMotorStepMillis = now;
  motorPhase = (motorPhase + motorDirection + 8) % 8;
  writeMotorPhase();

  if (motorMotion == MOTOR_SHAKE && --shakeStepsRemaining == 0) {
    if (--shakeSwingsRemaining == 0) {
      stopStepper();
    } else {
      motorDirection = -motorDirection;
      shakeStepsRemaining = SHAKE_STEPS_PER_SWING;
    }
  }
}

void updateCountdown(uint32_t now) {
  if (completionMessageActive) {
    if (now - completionMessageStartMillis >= COMPLETION_MESSAGE_DURATION_MS) {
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
    startStepperSpin(now);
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
  lastCountdownMillis = millis();
  startStepperShake(lastCountdownMillis);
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
      remainingSeconds += button.secondsToAdd;
      if (motorMotion == MOTOR_SPIN) {
        stopStepper();
      }
      drawTimer();
      return;
    }
  }
}

void setup() {
  for (uint8_t i = 0; i < 4; ++i) {
    pinMode(STEPPER_PINS[i], OUTPUT);
    digitalWrite(STEPPER_PINS[i], LOW);
  }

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
  updateCountdown(now);
  updateStepper(now);

  TSPoint point = touchScreen.getPoint();
  restoreDisplayPins();

  bool isTouched = point.z > MIN_PRESSURE && point.z < MAX_PRESSURE;
  if (!isTouched) {
    touchArmed = true;
    return;
  }

  uint32_t now = millis();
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
