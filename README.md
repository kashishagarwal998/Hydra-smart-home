# Hydra Smart Home

An IoT-enabled amphibious smart home prototype designed to operate on both land and water. The system combines smart home automation, security, GPS tracking, gas detection, facial recognition, and motor-based mobility.

## Project Overview

Hydra Smart Home is an intelligent amphibious housing prototype that integrates IoT, automation, security, and mobility into a single system.

The project uses two ESP32 microcontrollers. The Main ESP32 manages the primary smart-home automation, security, GPS monitoring, gas detection, web dashboard, and vehicle movement. A second ESP32 Slave is responsible for controlling the water/paddle motor system through UART serial communication.

The system is designed to demonstrate an adaptable smart home capable of functioning in both land and water environments.

## Features

- Smart home appliance automation
-  Automated lights and fan control
-  Servo-based door automation
-  Automatic curtain control
-  RFID-based access control
-  Facial recognition for door access
-  GPS-based location tracking
-  MQ2 gas detection and buzzer alert
-  Wi-Fi-enabled web dashboard
-  IoT control using Sinric Pro
-  Land vehicle/mobility control
-  Water/paddle motor control
-  Communication between Main ESP32 and Slave ESP32

## System Architecture

The Hydra Smart Home uses two ESP32 controllers.

### Main ESP32

The Main ESP32 is responsible for:

- Wi-Fi connectivity
- Web dashboard
- Smart-home appliance control
- Relay control
- Door and curtain servo control
- RFID authentication
- GPS monitoring
- MQ2 gas monitoring
- Buzzer alerts
- Facial-recognition commands
- Land vehicle motor control
- Sinric Pro integration
- Communication with the Slave ESP32

### Slave ESP32

The Slave ESP32 controls the water/paddle motor system.

It receives movement commands from the Main ESP32 through UART2:

| Command | Function |
|---|---|
| `F` | Forward |
| `B` | Backward |
| `L` | Left |
| `R` | Right |
| `S` | Stop |

The Slave ESP32 then converts these commands into motor-driver signals.

##  Hardware Components

- ESP32 Main Controller
- ESP32 Slave Controller
- Relay Module
- DC Motors
- Motor Driver
- Servo Motors
- RFID MFRC522 Module
- GPS Module
- MQ2 Gas Sensor
- Buzzer
- Wi-Fi
- Battery / Power Supply
- Wheels
- Water/Paddle Motor System
- Connecting Wires
- Smart-home appliances

## Software & Technologies

- Arduino IDE
- ESP32
- Embedded C / Arduino
- Wi-Fi
- Sinric Pro
- WebServer
- RFID / MFRC522
- TinyGPS++
- ESP32Servo
- Google Maps API
- 
- Serial/UART Communication

## Project Demo
[Watch Hydra Smart Home Demo](https://drive.google.com/file/d/1MqcZ9ywCGeEv1TjR0Cc9EzFSqFhUSI1S/view?usp=sharing)
