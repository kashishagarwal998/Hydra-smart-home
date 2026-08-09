/*************************************************
 🔥 ESP32 SLAVE (FOR YOUR MASTER CODE)
 Receives: F, B, L, R, S via UART2
*************************************************/

#include <Arduino.h>

// ── Motor Driver Pins (SAFE) ──
#define IN1 25
#define IN2 26
#define IN3 27
#define IN4 14

// ── UART2 for communication ──
HardwareSerial slaveSerial(2);

// ── Function declarations ──
void moveForward();
void moveBackward();
void turnLeft();
void turnRight();
void stopMotors();

void setup() {
  // Motor pins
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);

  // Motors OFF at start
  stopMotors();

  // Debug Serial (optional)
  Serial.begin(115200);

  // UART2 (IMPORTANT)
  slaveSerial.begin(9600, SERIAL_8N1, 16, 17); // RX, TX

  Serial.println("✅ SLAVE ESP32 READY");
}

void loop() {
  if (slaveSerial.available()) {
    char cmd = slaveSerial.read();

    Serial.print("Received: ");
    Serial.println(cmd);

    switch(cmd) {
      case 'F': moveForward(); break;
      case 'B': moveBackward(); break;
      case 'L': turnLeft(); break;
      case 'R': turnRight(); break;
      case 'S': stopMotors(); break;
      default: break;
    }
  }
}

// ── MOTOR LOGIC (MATCHED WITH YOUR MASTER) ──

void moveForward() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);

  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);
}

void moveBackward() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);

  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);
}

void turnLeft() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);

  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);
}

void turnRight() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);

  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);
}

void stopMotors() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);
}
