# M1 — Comprehensive Interrupt-Based Sense-Think-Act System

**Student:** Suryansh Dev Rawat
**Student ID:** 224923567
**Target Level:** QP4 (Distinction)

## Overview

An RFID-authorised water security system built for the M1 Real-Time and Embedded Systems task. The system senses water presence, a manual button press, and RFID card scans; decides how to respond based on current alarm/authorisation state; and acts by controlling a servo-driven valve, buzzer, and status LEDs.

The design simulates access control for a room containing water-sensitive equipment: unauthorised users cannot silence an active alarm or operate the valve — only a valid RFID scan followed by a button press can do so.

## Features

- **3 sensors:** water sensor, push button, RFID reader (MFRC522)
- **Pin Change Interrupt (PCINT0, PORTB group):** monitors water sensor (D8) and button (D9) via a shared ISR that identifies which pin triggered the interrupt
- **Timer Interrupt (Timer2):** drives an independent ~1-second heartbeat LED, running concurrently with sensor event handling
- **Interrupt-safe design:** no blocking calls inside any ISR; all logic runs in the main loop
- **Access-controlled actuation:** servo valve, alarm buzzer, and red/green status LEDs

## Repository Structure

```
M1-SenseThinkAct/
├── README.md
├── TaskM1.cpp              # Final Arduino source code
├── /diagrams
│   └── circuit_diagram.png # Labeled wiring diagram
├── /screenshots
│   ├── test1_water_unauthorised.png
│   ├── test2_rfid_valid_invalid.png
│   └── test3_heartbeat_independence.png
└── reflection_report.docx  # or .pdf — architecture, interrupt config, issues encountered
```

## Pin Connections

See `diagrams/circuit_diagram.png` for the full labeled wiring diagram, including power (5V/3.3V) and ground connections for every component.

| Component | Pin(s) |
|---|---|
| Water sensor | D8 |
| Push button | D9 |
| RFID (MFRC522) — SDA/SS | D10 |
| RFID (MFRC522) — RST | D7 |
| RFID (MFRC522) — MOSI/MISO/SCK | D11 / D12 / D13 |
| RFID (MFRC522) — VCC | 3.3V (not 5V) |
| Servo (valve) | D5 |
| Buzzer | D6 |
| Green LED (heartbeat) | D4 |
| Red LED (alarm) | D3 |

## How It Works

1. **Idle:** heartbeat LED blinks every ~1 second via Timer2, independent of all other activity.
2. **Water detected:** alarm activates (red LED + buzzer), valve closes automatically.
3. **RFID scan:** valid card authorises the user and opens the valve, clearing the alarm. Invalid cards are denied.
4. **Manual button:** only takes effect once a user is authorised via RFID — toggles the valve open/closed.

## How to Run

1. Open `TaskM1.cpp` in the Arduino IDE (or rename to `TaskM1.ino`).
2. Install the required libraries: `MFRC522`, `Servo` (both available via Library Manager).
3. Wire the components as shown in `diagrams/circuit_diagram.png`.
4. The authorised RFID card's UID is already set in `authorisedUID[]` in the code. If you need to authorise a different card, scan it once with Serial output enabled to read its UID, then update the array.
5. Upload to an Arduino Uno and open Serial Monitor at 9600 baud.

## Testing

Three test conditions were used to validate the system — see `reflection_report.docx` and the `/screenshots` folder for details and results.
