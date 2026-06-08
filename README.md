# CAN-Based Smart Parking and Fire Safety Monitoring System

## Overview

This project is an embedded smart parking and fire safety monitoring system developed using two S32K144 microcontrollers and Embedded C.

The system uses CAN Bus communication between two S32K144 boards:

* **SmartParking_A** acts as the sensor node.
* **SmartParking_B** acts as the actuator and display node.

SmartParking_A reads ultrasonic sensors, gas sensor, PIR motion sensor, and push buttons, then sends the processed data to SmartParking_B through CAN Bus. SmartParking_B receives the CAN frame and controls the entry/exit servos, LED, buzzer, and SPI LCD 12864 display.

## Features

* Two-node embedded system using CAN Bus communication
* Register-level FlexCAN configuration
* Standard CAN ID `0x555`
* HC-SR04 ultrasonic sensors for vehicle detection
* Vehicle detection threshold: distance less than `8 cm`
* Independent entry and exit gate control
* SG90 servo motor control using PWM and FTM module
* Parking slot counting with maximum capacity of 4 slots
* Full-parking protection for entry gate sensor
* No-car-inside protection for exit gate sensor
* Manual override buttons for entry and exit gates
* Gas/fire detection with emergency response
* 5-second fire hold mechanism after gas signal is cleared
* PIR motion detection
* LED and buzzer alert output
* SPI LCD 12864 real-time status display
* Group member display mode using a push button

## Hardware

* 2x S32K144 development boards
* CAN transceiver modules
* 2x HC-SR04 ultrasonic sensors
* 2x SG90 servo motors
* Gas sensor with digital output
* PIR motion sensor
* Push buttons
* Buzzer
* LED
* SPI LCD 12864

## Software and Tools

* Embedded C
* NXP S32 Design Studio
* S32 SDK
* FlexCAN
* FTM PWM
* GPIO
* SPI
* LCD 12864 library

## Repository Structure

```text
S32K144-Smart-Parking-CAN/
├── SmartParking_A/
│   └── Sensor node source code
├── SmartParking_B/
│   └── Actuator and display node source code
├── docs/
│   └── Project documentation, wiring diagrams, and images
├── README.md
└── .gitignore
```

## System Architecture

### SmartParking_A - Sensor Node

SmartParking_A is responsible for reading input devices and sending data to SmartParking_B.

Main functions of SmartParking_A:

* Read gas sensor status
* Read PIR motion sensor status
* Measure distance from two HC-SR04 ultrasonic sensors
* Read entry button, exit button, and LCD member display button
* Build an 8-byte CAN data frame
* Transmit sensor and command data to SmartParking_B

### SmartParking_B - Actuator and Display Node

SmartParking_B is responsible for receiving CAN data and controlling output devices.

Main functions of SmartParking_B:

* Receive and decode CAN frame from SmartParking_A
* Control entry and exit servo motors independently
* Manage parking slot count
* Control LED and buzzer
* Display system status on SPI LCD 12864
* Display group member information when the member button is pressed
* Handle fire emergency mode with 5-second hold time

## CAN Communication

### CAN Configuration

| Item                | Value                   |
| ------------------- | ----------------------- |
| CAN ID              | `0x555`                 |
| Encoded register ID | `0x15540000`            |
| Frame type          | Standard CAN data frame |
| Data length         | 8 bytes                 |
| CAN module          | FlexCAN0                |
| CAN RX pin          | PTE4                    |
| CAN TX pin          | PTE5                    |

## CAN Frame Format

SmartParking_A sends an 8-byte frame to SmartParking_B.

| Byte   | Field                | Description                          |
| ------ | -------------------- | ------------------------------------ |
| Byte 0 | Command              | Fixed command value `0xA5`           |
| Byte 1 | Gas status           | `0`: no gas, `1`: gas detected       |
| Byte 2 | Motion status        | `0`: no motion, `1`: motion detected |
| Byte 3 | Distance 1 high byte | High byte of entry sensor distance   |
| Byte 4 | Distance 1 low byte  | Low byte of entry sensor distance    |
| Byte 5 | Distance 2 high byte | High byte of exit sensor distance    |
| Byte 6 | Distance 2 low byte  | Low byte of exit sensor distance     |
| Byte 7 | Input command        | Sensor/button command bits           |

## Input Command Bits

| Bit   | Hex Value | Meaning                           |
| ----- | --------: | --------------------------------- |
| Bit 0 |    `0x01` | Entry sensor detected vehicle     |
| Bit 1 |    `0x02` | Exit sensor detected vehicle      |
| Bit 2 |    `0x04` | Entry button pressed              |
| Bit 3 |    `0x08` | Exit button pressed               |
| Bit 4 |    `0x10` | LCD member display button pressed |

## Pin Mapping

### SmartParking_A - Sensor Node

| Function                  | Pin   |
| ------------------------- | ----- |
| CAN0 RX                   | PTE4  |
| CAN0 TX                   | PTE5  |
| Gas sensor D0             | PTD5  |
| PIR sensor                | PTD10 |
| Entry HC-SR04 TRIG        | PTE0  |
| Entry HC-SR04 ECHO        | PTD17 |
| Exit HC-SR04 TRIG         | PTD14 |
| Exit HC-SR04 ECHO         | PTD13 |
| Entry button              | PTD8  |
| Exit button               | PTD9  |
| LCD member display button | PTD11 |

### SmartParking_B - Actuator and Display Node

| Function      | Pin / Module                                 |
| ------------- | -------------------------------------------- |
| CAN0 RX       | PTE4                                         |
| CAN0 TX       | PTE5                                         |
| Entry servo   | FTM1_CH4                                     |
| Exit servo    | FTM1_CH5                                     |
| Buzzer        | PTD5                                         |
| LED           | PTD10                                        |
| SPI LCD 12864 | Configured by S32 Design Studio SPI settings |

## Parking Logic

The system supports a maximum of 4 available parking slots.

| Parking Slot Value | Meaning                                                 |
| -----------------: | ------------------------------------------------------- |
|                `4` | Parking area is empty                                   |
|            `1 - 3` | Parking area has vehicles and still has available slots |
|                `0` | Parking area is full                                    |

### Entry Gate Logic

* Entry sensor detects a vehicle when distance is less than `8 cm`.
* If parking is full, the entry sensor will not open the entry gate.
* The entry button can manually open the entry gate even when the parking area is full.
* The entry servo will not be repeatedly triggered while it is already open.

### Exit Gate Logic

* Exit sensor detects a vehicle when distance is less than `8 cm`.
* If there is no vehicle inside, the exit sensor will not open the exit gate.
* The exit button can manually open the exit gate even when there is no vehicle inside.
* The exit servo will not be repeatedly triggered while it is already open.

### Independent Servo Control

The entry and exit servos work independently.

* The entry servo can open while the exit servo is open.
* The exit servo can open while the entry servo is open.
* Both servos can open at the same time if valid entry and exit requests occur together.

## Fire Safety Logic

The gas sensor is used for fire/emergency detection.

When gas is detected:

* Fire mode is activated immediately.
* Both servos open to support emergency release.
* LED turns on.
* Buzzer starts alarming.
* LCD displays the fire warning screen.

When the gas signal is cleared:

* Fire mode is still held for 5 seconds.
* After 5 seconds, the system returns to normal operation if no gas is detected again.

## LCD Display

SmartParking_B uses an SPI LCD 12864 display to show real-time system information.

Normal screen includes:

* Project/system title
* Number of available parking slots
* System status
* Gate status or motion status

Fire screen includes:

* Fire warning message

Group member screen includes:

* Group title
* Member role
* Member name
* Student ID

The group member screen is triggered by pressing the LCD member display button on SmartParking_A once. SmartParking_B then displays all group members sequentially, with each member shown for `1500 ms`, and automatically returns to the normal parking screen.

## How to Run

1. Open the `SmartParking_A` project in NXP S32 Design Studio.
2. Build and flash `SmartParking_A` to the first S32K144 board.
3. Open the `SmartParking_B` project in NXP S32 Design Studio.
4. Build and flash `SmartParking_B` to the second S32K144 board.
5. Connect both boards through CAN transceiver modules.
6. Connect sensors, buttons, servos, LCD, LED, and buzzer according to the pin mapping.
7. Power the system and test vehicle detection, entry/exit gate control, fire detection, and LCD display.

## My Responsibilities

* Designed and implemented the CAN-based communication between two S32K144 boards.
* Developed the SmartParking_A sensor node for reading ultrasonic sensors, gas sensor, PIR sensor, and push buttons.
* Developed the SmartParking_B actuator node for controlling servos, LED, buzzer, and SPI LCD.
* Implemented parking slot counting, manual override, fire hold, and LCD display logic.
* Tested and debugged the system on S32K144 hardware.

## Project Highlights

* Designed a two-node embedded system using CAN Bus communication
* Implemented register-level FlexCAN data transmission and reception
* Integrated multiple sensors and actuators into one embedded control system
* Developed real-time parking slot management logic
* Implemented independent entry and exit gate control
* Added manual override logic for safety and testing
* Implemented fire emergency response with 5-second hold mechanism
* Displayed real-time system status using SPI LCD 12864

## Author

* **Name:** Hoang Trong Khanh
* **Major:** Automotive Software Engineering
* **University:** FPT University HCMC
