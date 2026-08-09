/*************************************************************
 🏠 Smart Hydra Home + RFID + GPS + Alexa (Sinric Pro) + MQ2 Gas Alert + Face Recognition Door
 FIXES APPLIED:
   1. WiFi.persistent(true) moved BEFORE WiFi.begin()
   2. Reconnect logic checks ANY non-connected state (not just WL_DISCONNECTED)
   3. ESP.restart() watchdog after 5 failed reconnect attempts
   4. setup() motor stop uses direct pin writes (stopMotors() called server.send() before server started — crash fix)
   5. wifiRetryCount resets to 0 on successful connection
*************************************************************/

#include <WiFi.h>
#include <WebServer.h>
#include <SPI.h>
#include <MFRC522.h>
#include <ESP32Servo.h>
#include <TinyGPS++.h>
#include <HardwareSerial.h>
#include <SinricPro.h>
#include <SinricProSwitch.h>


// ── WiFi credentials ──────────────────────────────────────────────────────────
const char* ssid     = "StayHappyDear";
const char* password = "12345678";


// ── Sinric Pro credentials ────────────────────────────────────────────────────
#define APP_KEY     "e5f45f6e-df54-464f-b552-814068b243bc"
#define APP_SECRET  "beef06a8-bfc4-404f-bbcf-93f0190c8835-b19c6cd1-8806-41c6-ae76-439b79751b67"
#define SWITCH_ID_1 "690f18aefb7ad926788957e6"
#define SWITCH_ID_2 "690f198bfb7ad92678895829"
#define SWITCH_ID_3 "690f19176cf03d7232c5cb18"


// ── Relay logic (active-low relay board) ─────────────────────────────────────
#define RELAY_ACTIVE_LOW true
#if RELAY_ACTIVE_LOW
  #define RELAY_ON  LOW
  #define RELAY_OFF HIGH
#else
  #define RELAY_ON  HIGH
  #define RELAY_OFF LOW
#endif


// ── Relay pins ────────────────────────────────────────────────────────────────
#define RELAY_JAI_SHREE_RAM 32
#define RELAY_FAN           22
#define RELAY_LOWER_LIGHT   33
#define RELAY_UPPER_LIGHT   21


// ── Servo pins ────────────────────────────────────────────────────────────────
#define DOOR1_SERVO   15
#define DOOR2_SERVO    2
#define CURTAIN_SERVO  4


// ── DC Motor pins (ESP32 vehicle) ─────────────────────────────────────────────
#define LEFT_MOTOR_IN1  12
#define LEFT_MOTOR_IN2  13
#define RIGHT_MOTOR_IN1 14
#define RIGHT_MOTOR_IN2 27


// ── RFID ──────────────────────────────────────────────────────────────────────
#define SS_PIN  5
#define RST_PIN 25
MFRC522 mfrc522(SS_PIN, RST_PIN);
byte allowedUID[4] = {0xC7, 0x31, 0x7B, 0x05};


// ── GPS ───────────────────────────────────────────────────────────────────────
TinyGPSPlus gps;
HardwareSerial gpsSerial(1);
double latitude  = 0.0;
double longitude = 0.0;


// ── Web server ────────────────────────────────────────────────────────────────
WebServer server(80);
const char* googleApiKey = "AIzaSyC6cCoDPuWb2G84Yy2I7f4xaN5e4xkNA98";


// ── Servos & state ────────────────────────────────────────────────────────────
Servo door1, door2, curtain;
bool relayState[4]   = { false, false, false, false };
bool doorOpen[2]     = { false, false };
bool curtainOpen     = false;
bool door1OpenByRFID = false;
unsigned long door1OpenUntil     = 0;
const unsigned long DOOR1_OPEN_MS = 5000;


// ── MQ2 Gas Sensor ────────────────────────────────────────────────────────────
const int mq2Pin       = 34;
const int buzzerPin    = 26;
const int gasThreshold = 2000;
const unsigned long MQ2_READ_INTERVAL = 1000;
unsigned long lastMq2ReadMillis = 0;


// ── Buzzer state ──────────────────────────────────────────────────────────────
bool buzzerActive = false;
const unsigned long BUZZER_ON_DURATION  = 300;
const unsigned long BUZZER_OFF_DURATION = 200;
unsigned long lastBuzzerToggle = 0;
bool buzzerOnState = false;

const unsigned long MOD_WARN_BUZZ_DURATION = 100;
const unsigned long MOD_WARN_PAUSE         = 200;
bool modWarnActive = false;
unsigned long modWarnStart      = 0;
unsigned long lastModWarnToggle = 0;
bool modWarnState = false;


// ── Gas readings (global, updated by MQ2 task) ───────────────────────────────
float currentGasLevelPercent = 0.0;
int   currentSensorValue     = 0;
float currentVoltage         = 0.0;


// ── Door access log ───────────────────────────────────────────────────────────
String lastDoorAccessMessage = "No recent access attempt.";
String lastAccessUID         = "N/A";
String lastAccessColor       = "#928DAB";


// ── WiFi reconnect tracking (FIX: added retry counter) ───────────────────────
const unsigned long WIFI_RECONNECT_INTERVAL = 10000;
unsigned long lastWiFiReconnectAttempt = 0;
int wifiRetryCount = 0;   // FIX: tracks consecutive failed reconnect attempts


// ══════════════════════════════════════════════════════════════════════════════
//  Sinric Pro callback
// ══════════════════════════════════════════════════════════════════════════════
bool onPowerState(const String &deviceId, bool &state) {
  if      (deviceId == SWITCH_ID_1) { digitalWrite(RELAY_JAI_SHREE_RAM, state ? RELAY_ON : RELAY_OFF); relayState[0] = state; }
  else if (deviceId == SWITCH_ID_2) { digitalWrite(RELAY_FAN,           state ? RELAY_ON : RELAY_OFF); relayState[1] = state; }
  else if (deviceId == SWITCH_ID_3) { digitalWrite(RELAY_UPPER_LIGHT,   state ? RELAY_ON : RELAY_OFF); relayState[3] = state; }
  return true;
}


// ══════════════════════════════════════════════════════════════════════════════
//  Web dashboard
// ══════════════════════════════════════════════════════════════════════════════
void handleRoot() {
  String ip        = WiFi.localIP().toString();
  String gasColor  = (currentGasLevelPercent > 40.0) ? "#FF4500" : (currentGasLevelPercent > 20.0) ? "#FFA500" : "#32CD32";
  String gasStatus = (currentGasLevelPercent > 40.0) ? "DANGER"  : (currentGasLevelPercent > 20.0) ? "Warning" : "Safe";

  String html = R"====(
  <html>
  <head>
  <title>Smart Hydra Home</title>
  <style>
    body{background:linear-gradient(135deg,#1f1c2c,#928DAB);color:white;text-align:center;font-family:'Poppins',sans-serif;}
    h1{color:#FFD700;margin-top:15px;}
    .section{margin:20px auto;padding:20px;width:85%;background:rgba(255,255,255,0.1);border-radius:16px;box-shadow:0 4px 20px rgba(0,0,0,0.3);}
    button{background:rgba(255,255,255,0.1);border:2px solid #FFD700;color:white;padding:10px 25px;margin:8px;border-radius:10px;font-size:16px;cursor:pointer;transition:0.3s;}
    button:hover{background:#FFD700;color:#000;}
    .btn-stop{border-color:#FF4500;color:#FF4500;}
    .btn-stop:hover{background:#FF4500;color:#fff;}
    #map{width:90%;height:400px;margin:auto;border-radius:12px;}
    .gas-level,.access-log{font-size:20px;font-weight:bold;padding:10px;border-radius:8px;margin:10px 0;}
    .access-log p{font-size:16px;font-weight:normal;margin:5px 0;}
  </style>
  <script src="https://maps.googleapis.com/maps/api/js?key==GOOGLEKEY=="></script>
  <script>
    function initMap(){
      var loc={lat:==LAT==,lng:==LNG==};
      var map=new google.maps.Map(document.getElementById('map'),{zoom:15,center:loc});
      new google.maps.Marker({position:loc,map:map,title:'Hydra Home'});
    }
  </script>
  </head>
  <body onload="initMap()">
    <h1>Hydra Smart Home Dashboard</h1>
    <p>IP Address: <b>==IP==</b></p>

    <div class="section">
      <h2>Main Door Access Event</h2>
      <div class="access-log" style="background-color:==ACCESS_COLOR==;">
        <b>==ACCESS_MESSAGE==</b>
        <p>Source ID: ==ACCESS_UID==</p>
      </div>
    </div>

    <div class="section">
      <h2>Gas Sensor Status (MQ2)</h2>
      <div class="gas-level" style="background-color:==GAS_COLOR==;">
        Gas Level: <b>==GAS_LEVEL==%</b> (<b>==GAS_STATUS==</b>)
      </div>
      <p>Raw Analog: <b>==SENSOR_VALUE==</b> | Voltage: <b>==VOLTAGE== V</b></p>
    </div>

    <div class="section">
      <h2>Lights &amp; Fan</h2>
      <button onclick="location.href='/jai'">Jai Shree Ram Light</button>
      <button onclick="location.href='/fan'">Lower Light</button>
      <button onclick="location.href='/lower'">Fan</button>
      <button onclick="location.href='/upper'">Upper Light</button>
    </div>

    <div class="section">
      <h2>Doors &amp; Curtain</h2>
      <button onclick="location.href='/door1'">Main Door</button>
      <button onclick="location.href='/door2'">Balcony Door</button>
      <button onclick="location.href='/curtain'">Curtain</button>
    </div>

    <div class="section">
      <h2>&#x1F697; ESP32 Vehicle Control</h2>
      <button onclick="location.href='/forward'">&#x2B06; Backward</button><br>
      <button onclick="location.href='/left'">&#x2B05; Left</button>
      <button class="btn-stop" onclick="location.href='/stop'">&#x23F9; Stop</button>
      <button onclick="location.href='/right'">&#x27A1; Right</button><br>
      <button onclick="location.href='/backward'">&#x2B07; Forward</button>
    </div>

    <div class="section">
      <h2>Live GPS Location</h2>
      <div id="map"></div>
    </div>

    <div class="section">
      <h2>&#x1F6A3; ESP8266 Paddle Motor Control</h2>
      <button onclick="location.href='/espF'">&#x2B06; Forward</button><br>
      <button onclick="location.href='/espL'">&#x2B05; Left</button>
      <button class="btn-stop" onclick="location.href='/espS'">&#x23F9; Stop</button>
      <button onclick="location.href='/espR'">&#x27A1; Right</button><br>
      <button onclick="location.href='/espB'">&#x2B07; Backward</button>
    </div>

  </body></html>
  )====";

  html.replace("==GAS_LEVEL==",      String(currentGasLevelPercent, 1));
  html.replace("==SENSOR_VALUE==",   String(currentSensorValue));
  html.replace("==VOLTAGE==",        String(currentVoltage, 2));
  html.replace("==GAS_COLOR==",      gasColor);
  html.replace("==GAS_STATUS==",     gasStatus);
  html.replace("==ACCESS_MESSAGE==", lastDoorAccessMessage);
  html.replace("==ACCESS_UID==",     lastAccessUID);
  html.replace("==ACCESS_COLOR==",   lastAccessColor);
  html.replace("==LAT==",            String(latitude,  6));
  html.replace("==LNG==",            String(longitude, 6));
  html.replace("==IP==",             ip);
  html.replace("==GOOGLEKEY==",      googleApiKey);

  server.send(200, "text/html", html);
}


// ══════════════════════════════════════════════════════════════════════════════
//  Route handlers — relays, servos, motors
// ══════════════════════════════════════════════════════════════════════════════
void toggleRelay(int index, int relayPin) {
  relayState[index] = !relayState[index];
  digitalWrite(relayPin, relayState[index] ? RELAY_ON : RELAY_OFF);
  server.sendHeader("Location", "/");
  server.send(303);
}

void toggleDoor1() {
  doorOpen[0] = !doorOpen[0];
  door1.write(doorOpen[0] ? 90 : 0);
  server.sendHeader("Location", "/");
  server.send(303);
}

void toggleDoor2() {
  doorOpen[1] = !doorOpen[1];
  door2.write(doorOpen[1] ? 90 : 0);
  server.sendHeader("Location", "/");
  server.send(303);
}

void toggleCurtain() {
  curtainOpen = !curtainOpen;
  curtain.write(curtainOpen ? 90 : 10);
  server.sendHeader("Location", "/");
  server.send(303);
}


// ── ESP32 Vehicle Motors ──────────────────────────────────────────────────────


 // ── ESP32 Vehicle Motors ──────────────────────────────────────────────────────

// Forward (FIXED)
void moveForward() {
  digitalWrite(LEFT_MOTOR_IN1, HIGH);
  digitalWrite(LEFT_MOTOR_IN2, LOW);

  digitalWrite(RIGHT_MOTOR_IN1, LOW);   // reversed motor fix
  digitalWrite(RIGHT_MOTOR_IN2, HIGH);

  server.sendHeader("Location", "/");
  server.send(303);
}

// Backward (FIXED)
void moveBackward() {
  digitalWrite(LEFT_MOTOR_IN1, LOW);
  digitalWrite(LEFT_MOTOR_IN2, HIGH);

  digitalWrite(RIGHT_MOTOR_IN1, HIGH);  // reversed motor fix
  digitalWrite(RIGHT_MOTOR_IN2, LOW);

  server.sendHeader("Location", "/");
  server.send(303);
}

// Left turn
void turnLeft() {
  digitalWrite(LEFT_MOTOR_IN1, LOW);
  digitalWrite(LEFT_MOTOR_IN2, HIGH);

  digitalWrite(RIGHT_MOTOR_IN1, LOW);
  digitalWrite(RIGHT_MOTOR_IN2, HIGH);

  server.sendHeader("Location", "/");
  server.send(303);
}

// Right turn
void turnRight() {
  digitalWrite(LEFT_MOTOR_IN1, HIGH);
  digitalWrite(LEFT_MOTOR_IN2, LOW);

  digitalWrite(RIGHT_MOTOR_IN1, HIGH);
  digitalWrite(RIGHT_MOTOR_IN2, LOW);

  server.sendHeader("Location", "/");
  server.send(303);
}

// Stop
void stopMotors() {
  digitalWrite(LEFT_MOTOR_IN1, LOW);
  digitalWrite(LEFT_MOTOR_IN2, LOW);
  digitalWrite(RIGHT_MOTOR_IN1, LOW);
  digitalWrite(RIGHT_MOTOR_IN2, LOW);

  server.sendHeader("Location", "/");
  server.send(303);
}

// ── ESP8266 Paddle Motors via Serial ─────────────────────────────────────────
void espForward()  { Serial.write('F'); server.sendHeader("Location", "/"); server.send(303); }
void espBackward() { Serial.write('B'); server.sendHeader("Location", "/"); server.send(303); }
void espLeft()     { Serial.write('L'); server.sendHeader("Location", "/"); server.send(303); }
void espRight()    { Serial.write('R'); server.sendHeader("Location", "/"); server.send(303); }
void espStop()     { Serial.write('S'); server.sendHeader("Location", "/"); server.send(303); }


// ══════════════════════════════════════════════════════════════════════════════
//  setup()
// ══════════════════════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(9600);

  // ── Relays ──
  pinMode(RELAY_JAI_SHREE_RAM, OUTPUT);
  pinMode(RELAY_FAN,           OUTPUT);
  pinMode(RELAY_LOWER_LIGHT,   OUTPUT);
  pinMode(RELAY_UPPER_LIGHT,   OUTPUT);

  digitalWrite(RELAY_JAI_SHREE_RAM, RELAY_OFF);
  digitalWrite(RELAY_FAN,           RELAY_OFF);
  digitalWrite(RELAY_LOWER_LIGHT,   RELAY_OFF);
  digitalWrite(RELAY_UPPER_LIGHT,   RELAY_OFF);

  relayState[0] = false;
  relayState[1] = false;
  relayState[2] = false;
  relayState[3] = false;

  // ── Servos ──
  door1.attach(DOOR1_SERVO);
  door2.attach(DOOR2_SERVO);
  curtain.attach(CURTAIN_SERVO);
  door1.write(0);
  door2.write(0);
  curtain.write(10);

  // ── DC Motors ──
  pinMode(LEFT_MOTOR_IN1,  OUTPUT);
  pinMode(LEFT_MOTOR_IN2,  OUTPUT);
  pinMode(RIGHT_MOTOR_IN1, OUTPUT);
  pinMode(RIGHT_MOTOR_IN2, OUTPUT);
  // FIX: direct pin writes instead of stopMotors() which calls server.send()
  //      before the server has started — that caused a crash on power-up.
  digitalWrite(LEFT_MOTOR_IN1,  LOW);
  digitalWrite(LEFT_MOTOR_IN2,  LOW);
  digitalWrite(RIGHT_MOTOR_IN1, LOW);
  digitalWrite(RIGHT_MOTOR_IN2, LOW);

  // ── RFID ──
  SPI.begin(18, 19, 23, SS_PIN);
  delay(100);
  mfrc522.PCD_Init();
  delay(100);

  // ── GPS ──
  gpsSerial.begin(9600, SERIAL_8N1, 16, 17);

  // ── Buzzer ──
  pinMode(buzzerPin, OUTPUT);
  digitalWrite(buzzerPin, LOW);

  // ── WiFi ──
  // FIX 1: persistent(true) MUST come before WiFi.begin() so credentials are
  //         written to NVS flash before the connection attempt.
  // FIX 2: setAutoReconnect(true) is kept, but we also add our own robust
  //         reconnect loop in loop() because autoReconnect alone is not
  //         reliable after a hard power cut.
  WiFi.persistent(true);          // ← moved here (was after begin() before)
  WiFi.setAutoReconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    attempts++;
  }

  // ── Sinric Pro ──
  SinricProSwitch &sw1 = SinricPro[SWITCH_ID_1];
  SinricProSwitch &sw2 = SinricPro[SWITCH_ID_2];
  SinricProSwitch &sw3 = SinricPro[SWITCH_ID_3];
  sw1.onPowerState(onPowerState);
  sw2.onPowerState(onPowerState);
  sw3.onPowerState(onPowerState);
  SinricPro.begin(APP_KEY, APP_SECRET);
  SinricPro.onConnected([](){ });
  SinricPro.onDisconnected([](){ });

  // ── HTTP routes ──
  server.on("/",        handleRoot);
  server.on("/jai",     [](){ toggleRelay(0, RELAY_JAI_SHREE_RAM); });
  server.on("/fan",     [](){ toggleRelay(1, RELAY_FAN); });
  server.on("/lower",   [](){ toggleRelay(2, RELAY_LOWER_LIGHT); });
  server.on("/upper",   [](){ toggleRelay(3, RELAY_UPPER_LIGHT); });
  server.on("/door1",   toggleDoor1);
  server.on("/door2",   toggleDoor2);
  server.on("/curtain", toggleCurtain);
  server.on("/forward",  moveForward);
  server.on("/backward", moveBackward);
  server.on("/left",     turnLeft);
  server.on("/right",    turnRight);
  server.on("/stop",     stopMotors);
  server.on("/espF",     espForward);
  server.on("/espB",     espBackward);
  server.on("/espL",     espLeft);
  server.on("/espR",     espRight);
  server.on("/espS",     espStop);
  server.begin();
}


// ══════════════════════════════════════════════════════════════════════════════
//  Buzzer helper (non-blocking)
// ══════════════════════════════════════════════════════════════════════════════
void updateBuzzerState() {
  unsigned long now = millis();

  if (buzzerActive) {
    if (now - lastBuzzerToggle >= (buzzerOnState ? BUZZER_ON_DURATION : BUZZER_OFF_DURATION)) {
      buzzerOnState    = !buzzerOnState;
      lastBuzzerToggle = now;
      digitalWrite(buzzerPin, buzzerOnState ? HIGH : LOW);
    }
  } else if (modWarnActive) {
    if (now - lastModWarnToggle >= (modWarnState ? MOD_WARN_BUZZ_DURATION : MOD_WARN_PAUSE)) {
      modWarnState    = !modWarnState;
      lastModWarnToggle = now;
      digitalWrite(buzzerPin, modWarnState ? HIGH : LOW);
    }
  } else {
    digitalWrite(buzzerPin, LOW);
    buzzerOnState = false;
    modWarnState  = false;
  }
}


// ══════════════════════════════════════════════════════════════════════════════
//  loop()
// ══════════════════════════════════════════════════════════════════════════════
void loop() {
  server.handleClient();
  SinricPro.handle();

  unsigned long now = millis();

  // ── WiFi robust reconnect ─────────────────────────────────────────────────
  // FIX 3: Check ANY non-connected state, not just WL_DISCONNECTED.
  //         After a power cut the status is often WL_NO_SSID_AVAIL or
  //         WL_CONNECT_FAILED — the old code silently skipped those.
  // FIX 4: Increment a retry counter and call ESP.restart() after 5 failures
  //         so the board never stays stuck if WiFi gets into a bad state.
  if (WiFi.status() != WL_CONNECTED) {
    if (now - lastWiFiReconnectAttempt >= WIFI_RECONNECT_INTERVAL) {
      lastWiFiReconnectAttempt = now;
      wifiRetryCount++;
      WiFi.disconnect(true);   // force-clear any stuck state
      delay(100);
      WiFi.begin(ssid, password);

      if (wifiRetryCount >= 5) {
        // Hard restart — board will reconnect cleanly on reboot
        delay(1000);
        ESP.restart();
      }
    }
  } else {
    wifiRetryCount = 0;   // FIX 5: reset counter on successful connection
  }

  // ── RFID ──────────────────────────────────────────────────────────────────
  if (mfrc522.PICC_IsNewCardPresent() && mfrc522.PICC_ReadCardSerial()) {
    String scannedUID = "";
    for (byte i = 0; i < mfrc522.uid.size; i++) {
      scannedUID += String(mfrc522.uid.uidByte[i], HEX);
    }

    bool auth = true;
    for (byte i = 0; i < 4; i++) {
      if (mfrc522.uid.uidByte[i] != allowedUID[i]) { auth = false; break; }
    }

    if (auth) {
      lastDoorAccessMessage = "Authorized Card: Door Open";
      lastAccessUID         = scannedUID;
      lastAccessColor       = "#28A745";
      door1.write(90);
      digitalWrite(RELAY_FAN, RELAY_ON);
      relayState[2] = true;
      door1OpenByRFID = true;
      door1OpenUntil  = millis() + DOOR1_OPEN_MS;
    } else {
      lastDoorAccessMessage = "Unauthorized Card! Access Denied.";
      lastAccessUID         = scannedUID;
      lastAccessColor       = "#DC3545";
    }

    mfrc522.PICC_HaltA();
    mfrc522.PCD_StopCrypto1();
  }

  // ── Door auto-close after timer ───────────────────────────────────────────
  if (door1OpenByRFID && millis() > door1OpenUntil) {
    door1.write(0);
    door1OpenByRFID = false;
    digitalWrite(RELAY_LOWER_LIGHT, RELAY_OFF);
    relayState[2] = false;
    lastDoorAccessMessage = "Auto-Close: Door Closed & Light OFF";
    lastAccessUID = "System Timer";
    lastAccessColor = "#6C757D";
  }

  // ── GPS ───────────────────────────────────────────────────────────────────
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
    if (gps.location.isUpdated()) {
      latitude  = gps.location.lat();
      longitude = gps.location.lng();
    }
  }

  // ── MQ2 gas sensor ────────────────────────────────────────────────────────
  if (now - lastMq2ReadMillis >= MQ2_READ_INTERVAL) {
    lastMq2ReadMillis = now;
    int   sensorValue = analogRead(mq2Pin);
    float voltage     = sensorValue * (3.3f / 4095.0f);
    float gasLevel    = (float)map(sensorValue, 0, 4095, 0, 100);

    currentSensorValue     = sensorValue;
    currentVoltage         = voltage;
    currentGasLevelPercent = gasLevel;

    if (sensorValue > gasThreshold) {
      buzzerActive  = true;
      modWarnActive = false;
    } else if (sensorValue > 1900) {
      modWarnActive = true;
      buzzerActive  = false;
    } else {
      buzzerActive  = false;
      modWarnActive = false;
      digitalWrite(buzzerPin, LOW);
    }
  }

  updateBuzzerState();

  // ── Face recognition via USB Serial ──────────────────────────────────────
  if (Serial.available()) {
    String command = Serial.readStringUntil('\n');
    command.trim();
    if (command == "OPEN") {
      lastDoorAccessMessage = "Face Recognized: Opening Main Door";
      lastAccessUID         = "Face Recognition";
      lastAccessColor       = "#17A2B8";
      door1.write(90);
    } else if (command == "CLOSE") {
      lastDoorAccessMessage = "Face Session Ended: Closing Main Door";
      lastAccessUID         = "Face Recognition";
      lastAccessColor       = "#6C757D";
      door1.write(0);
    }
  }

  yield();
}
