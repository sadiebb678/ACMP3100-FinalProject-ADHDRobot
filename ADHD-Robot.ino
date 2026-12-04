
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
const int lightPin = 34;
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

// FULL4WIRE sequence: IN1, IN3, IN2, IN4
AccelStepper stepper(
  AccelStepper::FULL4WIRE,
  24, 28, 26, 30
);

// Approximately 1024 full steps = 180 degrees.
// Calibrate this value for your particular motor.
const long HALF_ROTATION_STEPS = 1024;

const float MOTOR_MAX_SPEED = 900.0;
const float MOTOR_ACCELERATION = 1800.0;

// ============================================================
// BUZZER SETTINGS
// ============================================================
const uint8_t buzzerPin = 32;

// true  = passive buzzer (variable pitch)
// false = active buzzer (fixed pitch)
const bool USE_PASSIVE_BUZZER = true;

bool buzzerActive = false;
bool buzzerOutputOn = false;

uint32_t buzzerStartMillis = 0;
uint32_t nextBuzzerToggleMillis = 0;

// ============================================================
// FINISH TUNE
// ============================================================
const int tuneNotes[] = {
  523, 659, 784, 1047, 784, 1047, 1319
};

const uint16_t tuneDurations[] = {
  180, 180, 180, 350, 180, 180, 500
};

const uint8_t TUNE_LENGTH =
  sizeof(tuneNotes) / sizeof(tuneNotes[0]);

bool tuneActive = false;
uint8_t tuneNoteIndex = 0;
uint32_t nextTuneMillis = 0;

// ============================================================
// SESSION CONTROL
// ============================================================
bool robotLogicEnabled = false;
bool timerEnding = false;

// ============================================================
// PIR TIMERS
// ============================================================
const uint32_t MOTION_DELAY_MS = 5000UL;
const uint32_t NO_MOTION_DELAY_MS = 7000UL;
const uint32_t NO_MOTION_BUZZER_DELAY_MS = 7000UL;
const uint32_t SAD_STAY_TIME_MS = 45000UL;

uint32_t motionTimerStart = 0;
uint32_t noMotionTimerStart = 0;

uint32_t lastPirPrintMillis = 0;
int previousPirState = -1;

// ============================================================
// MOTION STATES
// ============================================================
enum MotionState {
  HOME_HAPPY,
  MOVING_TO_SAD,
  AT_SAD,
  MOVING_TO_HAPPY
};

MotionState motionState = HOME_HAPPY;

uint32_t sadArrivalMillis = 0;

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

Button buttons[] = {
  { 32, 118, 82, 44,   60, "+1 Min"  },
  {126, 118, 82, 44,  600, "+10 Min" },
  { 32, 171, 82, 44, 1800, "+30 Min" },
  {126, 171, 82, 44, 3600, "+1 Hr"   }
};

// ============================================================
// TFT COUNTDOWN VARIABLES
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
// FUNCTION DECLARATIONS
// ============================================================
void drawScreen();
void drawTimer();
void drawStartButton();
void checkTouchscreen(uint32_t now);
void handleTouch(int16_t x, int16_t y);
void updateCountdown(uint32_t now);
void checkPIR(uint32_t now);
void updateBuzzer(uint32_t now);
void updateTune(uint32_t now);
void startBuzzer(uint32_t now);
void stopBuzzer();
void startFinishTune(uint32_t now);
void endSession(uint32_t now);
void updateTimerEndReturn(uint32_t now);
void restoreDisplayPins();
void clearTimer();
void drawCenteredText(
  const char *text,
  int16_t centerX,
  int16_t centerY,
  uint8_t textSize,
  uint16_t color
);

// ============================================================
// SETUP
// ============================================================
void setup() {

  Serial.begin(9600);
  
  pinMode(pirPin, INPUT);
  pinMode(buzzerPin, OUTPUT);
  pinMode(lightPin, OUTPUT);
  
  digitalWrite(lightPin, LOW);
  digitalWrite(buzzerPin, LOW);

  uint16_t ID = tft.readID();

  if (ID == 0xD3D3) {
    ID = 0x9486;
  }

  tft.begin(ID);
  tft.setRotation(0);

  stepper.setMaxSpeed(MOTOR_MAX_SPEED);
  stepper.setAcceleration(MOTOR_ACCELERATION);

  // Starting position is HAPPY.
  stepper.setCurrentPosition(0);

  // Robot logic remains disabled until START is pressed.
  robotLogicEnabled = false;

  drawScreen();

  Serial.println("System Ready.");
  Serial.println("Set the TFT timer and press START.");
  Serial.println("Robot logic is disabled.");
}

// ============================================================
// MAIN LOOP
// ============================================================
void loop() {

  uint32_t now = millis();

  updateCountdown(now);

  checkTouchscreen(now);

  // PIR behavior only runs during an active session.
  if (robotLogicEnabled) {
    checkPIR(now);
  }

  // Handles return to HAPPY when TFT timer expires.
  updateTimerEndReturn(now);

  updateBuzzer(now);
  updateTune(now);

  // Non-blocking stepper operation.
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

  restoreDisplayPins();

  bool isTouched =
    point.z > MIN_PRESSURE &&
    point.z < MAX_PRESSURE;

  if (!isTouched) {
    touchArmed = true;
    return;
  }

  if (!touchArmed || now - lastTouchMillis < 180) {
    return;
  }

  touchArmed = false;
  lastTouchMillis = now;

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
// DRAW CENTERED TEXT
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

  char displayText[20];
  const char *textToDraw;

  if (completionMessageActive) {

    textToDraw = "\\^o^/";

  } else {

    uint32_t hours = remainingSeconds / 3600;
    uint32_t minutes = (remainingSeconds % 3600) / 60;
    uint8_t seconds = remainingSeconds % 60;

    if (hours > 0) {

      // Example: 1:05:30
      snprintf(
        displayText,
        sizeof(displayText),
        "%lu:%02lu:%02u",
        (unsigned long)hours,
        (unsigned long)minutes,
        seconds
      );

    } else {

      // Example: 05:30
      snprintf(
        displayText,
        sizeof(displayText),
        "%02lu:%02u",
        (unsigned long)minutes,
        seconds
      );
    }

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
    digitalWrite(lightPin, LOW);

    completionMessageActive = true;
    completionMessageStartMillis = now;

    drawTimer();
    drawStartButton();

    endSession(now);

  } else {

    remainingSeconds -= elapsedSeconds;
    drawTimer();
  }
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
  digitalWrite(lightPin, LOW);
  remainingSeconds = 0;
  countdownActive = false;
  completionMessageActive = false;

  robotLogicEnabled = false;

  // Clearing the timer cancels any pending finish tune.
  tuneActive = false;
  stopBuzzer();

  // Do not interrupt a motor movement abruptly.
  // If a movement is underway, the next START is blocked
  // until the movement is completed.
  lastCountdownMillis = millis();

  drawTimer();
  drawStartButton();

  Serial.println("Timer cleared. Robot logic disabled.");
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
      remainingSeconds > 0 &&
      !timerEnding &&
      stepper.distanceToGo() == 0 &&
      !tuneActive
    ) {

      // Start TFT countdown.
      countdownActive = true;
      lastCountdownMillis = millis();

      // Turn on light to signify robot is on
      digitalWrite(lightPin, HIGH);

      // Enable robot logic.
      robotLogicEnabled = true;

      // Begin a fresh PIR cycle.
      motionTimerStart = millis();
      noMotionTimerStart = millis();
      previousPirState = -1;

      lastPirPrintMillis = 0;

      Serial.println();
      Serial.println("TIMER STARTED!");
      Serial.println("Robot logic enabled.");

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

      if (!countdownActive && !timerEnding) {

        completionMessageActive = false;

        remainingSeconds += button.secondsToAdd;

        drawTimer();
      }

      return;
    }
  }
}

// ============================================================
// START WARNING BUZZER
// ============================================================
void startBuzzer(uint32_t now) {

  buzzerActive = true;
  buzzerOutputOn = false;

  buzzerStartMillis = now;
  nextBuzzerToggleMillis = now;

  Serial.println();
  Serial.println("BUZZER STARTED!");
  Serial.println("Beeping will get faster.");

  if (USE_PASSIVE_BUZZER) {
    Serial.println("Passive buzzer: pitch will increase.");
  } else {
    Serial.println("Active buzzer: fixed pitch.");
  }
}

// ============================================================
// STOP BUZZER
// ============================================================
void stopBuzzer() {

  buzzerActive = false;
  buzzerOutputOn = false;

  noTone(buzzerPin);
  digitalWrite(buzzerPin, LOW);
}

// ============================================================
// UPDATE WARNING BUZZER
// ============================================================
void updateBuzzer(uint32_t now) {

  if (!buzzerActive) {
    return;
  }

  uint32_t elapsed = now - buzzerStartMillis;

  uint32_t progress = min(elapsed, 38000UL);

  int beepInterval = map(
    progress,
    0,
    38000,
    1000,
    150
  );

  int beepFrequency = map(
    progress,
    0,
    38000,
    400,
    2500
  );

  int beepDuration = min(100, beepInterval / 2);

  if (now >= nextBuzzerToggleMillis) {

    buzzerOutputOn = !buzzerOutputOn;

    if (buzzerOutputOn) {

      if (USE_PASSIVE_BUZZER) {
        tone(buzzerPin, beepFrequency);
      } else {
        digitalWrite(buzzerPin, HIGH);
      }

      nextBuzzerToggleMillis = now + beepDuration;

    } else {

      noTone(buzzerPin);
      digitalWrite(buzzerPin, LOW);

      nextBuzzerToggleMillis =
        now + (beepInterval - beepDuration);
    }
  }
}

// ============================================================
// START FINISH TUNE
// ============================================================
void startFinishTune(uint32_t now) {

  Serial.println();
  Serial.println("HAPPY POSITION REACHED!");
  Serial.println("Playing finish tune.");

  tuneActive = true;
  tuneNoteIndex = 0;
  nextTuneMillis = now;
}

// ============================================================
// UPDATE FINISH TUNE
// ============================================================
void updateTune(uint32_t now) {

  if (!tuneActive) {
    return;
  }

  if (now < nextTuneMillis) {
    return;
  }

  if (tuneNoteIndex >= TUNE_LENGTH) {

    tuneActive = false;

    noTone(buzzerPin);
    digitalWrite(buzzerPin, LOW);

    Serial.println("Finish tune completed.");

    return;
  }

  int frequency = tuneNotes[tuneNoteIndex];

  uint16_t duration = tuneDurations[tuneNoteIndex];

  if (frequency > 0) {

    // Passive buzzer plays the melody.
    // Active buzzer produces its fixed pitch.
    tone(buzzerPin, frequency, duration - 20);

  } else {

    noTone(buzzerPin);
  }

  nextTuneMillis = now + duration;

  tuneNoteIndex++;
}

// ============================================================
// END SESSION WHEN TFT TIMER REACHES ZERO
// ============================================================
void endSession(uint32_t now) {

  Serial.println();
  Serial.println("TFT TIMER FINISHED!");
  Serial.println("Disabling PIR logic.");

  robotLogicEnabled = false;
  timerEnding = true;

  stopBuzzer();

  tuneActive = false;
  noTone(buzzerPin);

  // If already at HAPPY, play the tune immediately.
  if (
    motionState == HOME_HAPPY &&
    stepper.distanceToGo() == 0
  ) {

    timerEnding = false;

    startFinishTune(now);
  }
}

// ============================================================
// RETURN TO HAPPY AFTER TFT TIMER ENDS
// ============================================================
void updateTimerEndReturn(uint32_t now) {

  if (!timerEnding) {
    return;
  }

  switch (motionState) {

    case HOME_HAPPY:

      if (stepper.distanceToGo() == 0) {

        timerEnding = false;
        startFinishTune(now);
      }

      break;

    case MOVING_TO_SAD:

      // Finish reaching SAD, then continue forward.
      if (stepper.distanceToGo() == 0) {

        Serial.println("Reached SAD.");
        Serial.println("Continuing forward to HAPPY.");

        stepper.move(HALF_ROTATION_STEPS);

        motionState = MOVING_TO_HAPPY;
      }

      break;

    case AT_SAD:

      Serial.println("Returning forward to HAPPY.");

      stepper.move(HALF_ROTATION_STEPS);

      motionState = MOVING_TO_HAPPY;

      break;

    case MOVING_TO_HAPPY:

      if (stepper.distanceToGo() == 0) {

        Serial.println("Reached HAPPY position.");

        motionState = HOME_HAPPY;
        timerEnding = false;

        startFinishTune(now);
      }

      break;
  }
}

// ============================================================
// PIR MOTION CONTROL
// ============================================================
void checkPIR(uint32_t now) {

  int currentPirState = digitalRead(pirPin);

  // ==========================================
  // DETECT PIR STATE CHANGES
  // ==========================================
  if (currentPirState != previousPirState) {

    previousPirState = currentPirState;

    if (currentPirState == HIGH) {

      motionTimerStart = now;

      Serial.println();
      Serial.println("!!! MOTION DETECTED !!!");
      Serial.println("Motion timer started: 5 seconds.");

    } else {

      noMotionTimerStart = now;

      Serial.println();
      Serial.println("NO MOTION DETECTED!");
      Serial.println("No-motion countdown started: 7 seconds.");
    }

    lastPirPrintMillis = 0;
  }

  // ==========================================
  // MOTION TIMER: RESTART EVERY 5 SECONDS
  // ==========================================
  if (currentPirState == HIGH) {

    if (now - motionTimerStart >= MOTION_DELAY_MS) {

      motionTimerStart = now;

      Serial.println(
        "Motion continues. Restarting 5-second timer."
      );
    }
  }

  // ==========================================
  // NO-MOTION COUNTDOWN DISPLAY
  // ==========================================
  else {

    uint32_t elapsed = now - noMotionTimerStart;

    uint32_t remaining =
      elapsed >= NO_MOTION_DELAY_MS
        ? 0
        : (NO_MOTION_DELAY_MS - elapsed + 999) / 1000;

    if (now - lastPirPrintMillis >= 1000UL) {

      lastPirPrintMillis = now;

      Serial.print("No-motion countdown: ");
      Serial.print(remaining);
      Serial.println(" seconds");
    }
  }

  // ==========================================
  // MOTOR AND BUZZER STATE MACHINE
  // ==========================================
  switch (motionState) {

    // ------------------------------------------
    // HAPPY: WAIT FOR FIRST 7 SECONDS
    // ------------------------------------------
    case HOME_HAPPY:

      if (
        currentPirState == LOW &&
        now - noMotionTimerStart >= NO_MOTION_DELAY_MS
      ) {

        Serial.println();
        Serial.println("7 seconds without motion.");
        Serial.println("Rotating 180 degrees to SAD.");

        // Move forward 180 degrees.
        stepper.move(HALF_ROTATION_STEPS);

        motionState = MOVING_TO_SAD;
      }

      break;

    // ------------------------------------------
    // MOVING TO SAD
    // ------------------------------------------
    case MOVING_TO_SAD:

      // Finish the entire movement.
      // Motion does not reverse the motor.
      if (stepper.distanceToGo() == 0) {

        Serial.println("Reached SAD position.");

        sadArrivalMillis = now;

        // Start a fresh second countdown.
        noMotionTimerStart = now;

        Serial.println(
          "Starting second 7-second no-motion countdown."
        );

        motionState = AT_SAD;
      }

      break;

    // ------------------------------------------
    // AT SAD: WAIT, BUZZ, THEN RETURN
    // ------------------------------------------
    case AT_SAD:

      // Motion resets the second countdown.
      if (currentPirState == HIGH) {

        noMotionTimerStart = now;

        if (buzzerActive) {

          Serial.println(
            "Motion detected. Stopping buzzer."
          );

          stopBuzzer();
        }
      }

      // Start buzzer after another 7 seconds
      // of continuous no motion.
      if (
        currentPirState == LOW &&
        !buzzerActive &&
        now - noMotionTimerStart >= NO_MOTION_BUZZER_DELAY_MS
      ) {

        Serial.println();
        Serial.println("Second 7-second countdown finished.");

        startBuzzer(now);
      }

      // 45 seconds total at SAD.
      if (now - sadArrivalMillis >= SAD_STAY_TIME_MS) {

        Serial.println();
        Serial.println("45 seconds at SAD completed.");

        stopBuzzer();

        Serial.println(
          "Rotating another 180 degrees forward to HAPPY."
        );

        // Continue another 180 degrees forward.
        stepper.move(HALF_ROTATION_STEPS);

        motionState = MOVING_TO_HAPPY;
      }

      break;

    // ------------------------------------------
    // MOVING BACK TO HAPPY
    // ------------------------------------------
    case MOVING_TO_HAPPY:

      if (stepper.distanceToGo() == 0) {

        Serial.println("Reached HAPPY position.");

        noMotionTimerStart = now;

        motionState = HOME_HAPPY;
      }

      break;
  }
}
