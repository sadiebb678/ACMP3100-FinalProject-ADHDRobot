
#include <AccelStepper.h>
#include <MCUFRIEND_kbv.h>
#include <TouchScreen.h>

// ============================================================
// TFT DISPLAY
// ============================================================

MCUFRIEND_kbv tft;

// ============================================================
// PIN DEFINITIONS
// ============================================================

const int pirPin = 22;

// Touchscreen pins
const int XP = 8;
const int XM = A2;
const int YP = A3;
const int YM = 9;

const int TOUCH_RESISTANCE = 300;

TouchScreen touchScreen(XP, YP, XM, YM, TOUCH_RESISTANCE);

// ============================================================
// TOUCHSCREEN CALIBRATION
// ============================================================

const int TS_LEFT = 917;
const int TS_RIGHT = 121;
const int TS_TOP = 68;
const int TS_BOTTOM = 904;

const int MIN_PRESSURE = 10;
const int MAX_PRESSURE = 1000;

// ============================================================
// DISPLAY SETTINGS
// ============================================================

const uint16_t COLOR_WHITE = 0xFFFF;
const uint16_t COLOR_BLACK = 0x0000;
const uint16_t COLOR_BUTTON = 0xD6BA;
const uint16_t COLOR_POWER = 0xD6BA;

const int16_t START_X = 32;
const int16_t START_Y = 232;
const int16_t START_WIDTH = 176;
const int16_t START_HEIGHT = 42;

// ============================================================
// STEPPER MOTOR
// ============================================================

// ULN2003 pins:
// IN1 = 24
// IN2 = 25
// IN3 = 26
// IN4 = 27
//
// HALF4WIRE sequence: IN1, IN3, IN2, IN4

AccelStepper stepper(
  AccelStepper::HALF4WIRE,
  24, 28, 26, 30
);

// 4096 steps = approximately 360 degrees
const long activePosition = 2048;
const long homePosition = 0;

// ============================================================
// BUTTON CLASS
// ============================================================

struct Button {
  int16_t x;
  int16_t y;
  int16_t width;
  int16_t height;
  uint32_t secondsToAdd;
  const char *label;
};

// Timer buttons

Button buttons[] = {
  { 32, 118, 82, 44,   60, "+1 Min"  },
  {126, 118, 82, 44,  600, "+10 Min" },
  { 32, 171, 82, 44, 1800, "+30 Min" },
  {126, 171, 82, 44, 3600, "+1 Hr"   }
};

// ============================================================
// TIMER VARIABLES
// ============================================================

uint32_t remainingSeconds = 0;

bool countdownActive = false;
uint32_t lastCountdownMillis = 0;

bool completionMessageActive = false;
uint32_t completionMessageStartMillis = 0;

// ============================================================
// TOUCHSCREEN VARIABLES
// ============================================================

bool touchArmed = true;
uint32_t lastTouchMillis = 0;

// ============================================================
// PIR VARIABLES
// ============================================================

int lastPirState = LOW;

// ============================================================
// SETUP
// ============================================================

void setup() {

  Serial.begin(9600);

  pinMode(pirPin, INPUT);

  // Initialize TFT display

  uint16_t ID = tft.readID();

  if (ID == 0xD3D3) {
    ID = 0x9486;
  }

  tft.begin(ID);
  tft.setRotation(0);

  // Initialize stepper motor

  stepper.setMaxSpeed(550.0);
  stepper.setAcceleration(1200.0);
  stepper.setCurrentPosition(0);

  // Read initial PIR state

  lastPirState = digitalRead(pirPin);

  if (lastPirState == HIGH) {
    stepper.moveTo(activePosition);
  }

  // Draw initial screen

  drawScreen();

  Serial.println("System Ready.");
  Serial.println("Waiting for PIR motion...");
}

// ============================================================
// MAIN LOOP
// ============================================================

void loop() {

  uint32_t now = millis();

  // 1. Update countdown timer
  updateCountdown(now);

  // 2. Check touchscreen
  checkTouchscreen(now);

  // 3. Check PIR sensor
  checkPIR();

  // 4. Run stepper motor independently
  if (stepper.distanceToGo() != 0) {

    stepper.enableOutputs();
    stepper.run();

  } else {

    stepper.disableOutputs();

  }

}

// ============================================================
// TOUCHSCREEN
// ============================================================

void checkTouchscreen(uint32_t now) {

  TSPoint point = touchScreen.getPoint();

  // Restore TFT display pins after touchscreen reading

  restoreDisplayPins();

  bool isTouched =
    point.z > MIN_PRESSURE &&
    point.z < MAX_PRESSURE;

  // Re-arm touchscreen after finger is released

  if (!isTouched) {
    touchArmed = true;
    return;
  }

  // Prevent repeated touches

  if (!touchArmed || now - lastTouchMillis < 180) {
    return;
  }

  touchArmed = false;
  lastTouchMillis = now;

  // Convert touchscreen coordinates

  int16_t x = map(
    point.x,
    TS_LEFT,
    TS_RIGHT,
    0,
    tft.width()
  );

  int16_t y = map(
    point.y,
    TS_TOP,
    TS_BOTTOM,
    0,
    tft.height()
  );

  x = constrain(x, 0, tft.width() - 1);
  y = constrain(y, 0, tft.height() - 1);

  handleTouch(x, y);
}

// ============================================================
// PIR SENSOR
// ============================================================

void checkPIR() {

  int currentPirState = digitalRead(pirPin);

  // Only update target when PIR state changes

  if (currentPirState != lastPirState) {

    if (currentPirState == HIGH) {

      Serial.println(
        "Motion DETECTED -> Moving to target position"
      );

      stepper.moveTo(activePosition);

    } else {

      Serial.println(
        "Motion STOPPED -> Returning to home position"
      );

      stepper.moveTo(homePosition);

    }

    lastPirState = currentPirState;
  }
}

// ============================================================
// TFT SCREEN FUNCTIONS
// ============================================================

void drawCenteredText(
  const char *text,
  int16_t centerX,
  int16_t centerY,
  uint8_t textSize,
  uint16_t color
) {

  int16_t x1;
  int16_t y1;

  uint16_t textWidth;
  uint16_t textHeight;

  tft.setTextSize(textSize);
  tft.setTextColor(color);

  tft.getTextBounds(
    text,
    0,
    0,
    &x1,
    &y1,
    &textWidth,
    &textHeight
  );

  tft.setCursor(
    centerX - textWidth / 2 - x1,
    centerY - textHeight / 2 - y1
  );

  tft.print(text);
}

// ============================================================
// POWER BUTTON
// ============================================================

void drawPowerButton() {

  const int16_t centerX = tft.width() - 34;
  const int16_t centerY = 35;

  tft.fillCircle(centerX, centerY, 20, COLOR_POWER);

  tft.drawCircle(centerX, centerY, 20, COLOR_POWER);

  tft.drawCircle(
    centerX,
    centerY + 1,
    8,
    COLOR_BLACK
  );

  tft.fillRect(
    centerX - 10,
    centerY - 12,
    20,
    10,
    COLOR_POWER
  );

  tft.drawLine(
    centerX,
    centerY - 14,
    centerX,
    centerY - 2,
    COLOR_BLACK
  );
}

// ============================================================
// TIMER BUTTONS
// ============================================================

void drawButton(const Button &button) {

  tft.fillRoundRect(
    button.x,
    button.y,
    button.width,
    button.height,
    4,
    COLOR_BUTTON
  );

  drawCenteredText(
    button.label,
    button.x + button.width / 2,
    button.y + button.height / 2,
    1,
    COLOR_BLACK
  );
}

// ============================================================
// DRAW TIMER
// ============================================================

void drawTimer() {

  char displayText[16];

  const char *textToDraw;

  if (completionMessageActive) {

    textToDraw = "\\^o^/";

  } else {

    uint32_t minutes = remainingSeconds / 60;
    uint8_t seconds = remainingSeconds % 60;

    snprintf(
      displayText,
      sizeof(displayText),
      "%lu:%02u",
      (unsigned long)minutes,
      seconds
    );

    textToDraw = displayText;
  }

  tft.fillRect(
    12,
    59,
    tft.width() - 24,
    39,
    COLOR_WHITE
  );

  drawCenteredText(
    textToDraw,
    tft.width() / 2,
    78,
    4,
    COLOR_BLACK
  );
}

// ============================================================
// START BUTTON
// ============================================================

void drawStartButton() {

  tft.fillRoundRect(
    START_X,
    START_Y,
    START_WIDTH,
    START_HEIGHT,
    4,
    COLOR_BUTTON
  );

  drawCenteredText(
    countdownActive ? "RUNNING" : "START",
    START_X + START_WIDTH / 2,
    START_Y + START_HEIGHT / 2,
    2,
    COLOR_BLACK
  );
}

// ============================================================
// DRAW ENTIRE SCREEN
// ============================================================

void drawScreen() {

  tft.fillScreen(COLOR_WHITE);

  drawPowerButton();

  drawTimer();

  drawCenteredText(
    "Set Timer",
    tft.width() / 2,
    105,
    1,
    COLOR_BLACK
  );

  for (
    uint8_t i = 0;
    i < sizeof(buttons) / sizeof(buttons[0]);
    ++i
  ) {

    drawButton(buttons[i]);
  }

  drawStartButton();
}

// ============================================================
// COUNTDOWN TIMER
// ============================================================

void updateCountdown(uint32_t now) {

  // Completion message stays visible for 3 seconds

  if (completionMessageActive) {

    if (
      now - completionMessageStartMillis >= 3000UL
    ) {

      completionMessageActive = false;
      drawTimer();

    }

    return;
  }

  if (!countdownActive) {
    return;
  }

  uint32_t elapsedSeconds =
    (now - lastCountdownMillis) / 1000UL;

  if (elapsedSeconds == 0) {
    return;
  }

  lastCountdownMillis += elapsedSeconds * 1000UL;

  if (elapsedSeconds >= remainingSeconds) {

    remainingSeconds = 0;

    countdownActive = false;

    completionMessageActive = true;

    completionMessageStartMillis = now;

    drawStartButton();

  } else {

    remainingSeconds -= elapsedSeconds;

  }

  drawTimer();
}

// ============================================================
// RESTORE TFT PINS
// ============================================================

void restoreDisplayPins() {

  pinMode(XM, OUTPUT);
  pinMode(YP, OUTPUT);
}

// ============================================================
// CLEAR TIMER
// ============================================================

void clearTimer() {

  remainingSeconds = 0;

  countdownActive = false;

  completionMessageActive = false;

  lastCountdownMillis = millis();

  drawTimer();

  drawStartButton();
}

// ============================================================
// HANDLE TOUCH INPUT
// ============================================================

void handleTouch(int16_t x, int16_t y) {

  const int16_t powerX = tft.width() - 34;
  const int16_t powerY = 35;

  // POWER / CLEAR BUTTON

  if (
    x >= powerX - 32 &&
    x < tft.width() &&
    y >= powerY - 30 &&
    y <= powerY + 30
  ) {

    clearTimer();
    return;
  }

  // START BUTTON

  if (
    x >= START_X &&
    x < START_X + START_WIDTH &&
    y >= START_Y &&
    y < START_Y + START_HEIGHT
  ) {

    if (
      !countdownActive &&
      remainingSeconds > 0
    ) {

      countdownActive = true;

      lastCountdownMillis = millis();

      drawStartButton();
    }

    return;
  }

  // TIMER ADDITION BUTTONS

  for (
    uint8_t i = 0;
    i < sizeof(buttons) / sizeof(buttons[0]);
    ++i
  ) {

    const Button &button = buttons[i];

    if (
      x >= button.x &&
      x < button.x + button.width &&
      y >= button.y &&
      y < button.y + button.height
    ) {

      completionMessageActive = false;

      remainingSeconds += button.secondsToAdd;

      drawTimer();

      return;
    }
  }
}
