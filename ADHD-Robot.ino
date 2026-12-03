#include <AccelStepper.h>

// --- Pin Definitions (Arduino Mega) ---
const int pirPin = 22;

// ULN2003 Driver Pins: IN1=24, IN2=25, IN3=26, IN4=27
// AccelStepper requires the sequence: IN1, IN3, IN2, IN4
AccelStepper stepper(AccelStepper::FULL4WIRE, 24, 28, 26, 30);

// --- Position Settings (4096 steps = 360 degrees) ---
const long activePosition = 2048; // 180 degrees when motion is detected
const long homePosition = 0;      // 0 degrees when no motion is present

int lastPirState = LOW;

void setup() {
  Serial.begin(9600);
  pinMode(pirPin, INPUT);

  // Safe speed & acceleration limits for 28BYJ-48 torque
  stepper.setMaxSpeed(550.0);     // Max 800 steps/sec (prevents stalling)
  stepper.setAcceleration(1200.0); // Smooth ramp up/down
  stepper.setCurrentPosition(0);  // Set power-on position as 0

  Serial.println("System Ready. Waiting for PIR motion...");
}

void loop() {
  int currentPirState = digitalRead(pirPin);

  // Print status updates only when the PIR state changes
  if (currentPirState != lastPirState) {
    if (currentPirState == HIGH) {
      Serial.println("Motion DETECTED -> Moving to target position");
    } else {
      Serial.println("Motion STOPPED -> Returning to home position");
    }
    lastPirState = currentPirState;
  }

  // Set target based on PIR sensor state
  if (currentPirState == HIGH) {
    stepper.moveTo(activePosition);
  } else {
    stepper.moveTo(homePosition);
  }

  // Run the stepper if it hasn't reached its target; otherwise power down coils
  if (stepper.distanceToGo() != 0) {
    stepper.enableOutputs();
    stepper.run();
  } else {
    stepper.disableOutputs(); // Keeps the 28BYJ-48 cool while holding via gears
  }
}
