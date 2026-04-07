# Machine Health Monitor

## Introduction

Low-cost embedded health monitor for industrial equipment — detects anomalies in vibration, temperature, and humidity in real time using signal processing on a bare-metal AVR microcontroller.

This project addresses one of the most common causes of unplanned industrial downtime: unexpected equipment failure. Most predictive maintenance systems rely on a key principle — healthy machines have a consistent vibration signature, and faults change it. This monitor captures that signature during a calibration phase, then continuously compares live readings against it to detect developing problems before they become failures.

---

## System Architecture

```mermaid
flowchart LR
    MPU["MPU-6050<br/>50Hz I2C"]:::sensor
    DHT["DHT11<br/>Temp / Humid"]:::sensor
    RMS["RMS Engine<br/>50-sample window"]:::core
    FSM["Alert FSM<br/>NORMAL/WARN/ALERT"]:::core
    LCD["LCD1602<br/>4Hz refresh"]:::output
    LED["RGB LED<br/>Status"]:::output
    BUZ["Buzzer<br/>Alert tone"]:::output
    SER["Serial Output<br/>115200 baud"]:::output
    PY["Python Visualizer<br/>matplotlib"]:::host

    MPU --> RMS --> FSM
    DHT --> FSM
    FSM --> LCD
    FSM --> LED
    FSM --> BUZ
    FSM --> SER --> PY

    classDef sensor fill:#222222,stroke:#cccccc,stroke-width:2px,color:#ffffff;
    classDef core   fill:#222222,stroke:#cccccc,stroke-width:2px,color:#ffffff;
    classDef output fill:#222222,stroke:#cccccc,stroke-width:2px,color:#ffffff;
    classDef host   fill:#222222,stroke:#cccccc,stroke-width:2px,color:#ffffff;
```

---

## Key Features

| Category | Detail |
|---|---|
| Vibration sensing | MPU-6050 sampled at 50Hz via direct I2C register reads |
| RMS engine | 50-sample circular buffer, baseline seeded on calibration complete |
| Alert states | WARNING at 50% of tolerance band, ALERT at 100%, independently configurable per sensor |
| Environmental | DHT11 temperature and humidity monitored alongside vibration |
| Local UI | 16×2 LCD, 4 scrollable screens, RGB status LED, active buzzer |
| Remote input | IR remote — power, calibrate, navigate, tolerance adjust |
| Telemetry | CSV over serial at 115200 baud, 50Hz, parsed by Python visualizer |

---

## Hardware

| Component | Role |
|---|---|
| Arduino Uno (Elegoo) | Main MCU, ATmega328P @ 16MHz |
| MPU-6050 | 3-axis accelerometer, I2C 0x68 |
| DHT11 | Temperature and humidity |
| LCD1602 16-pin | Local display, 4-bit mode |
| RGB LED common cathode | Status indicator, 220Ω per leg |
| Active buzzer | Audible alert |
| IR receiver + Elegoo remote | All user input |

### Pinout

```
D2   Buzzer
D3   RGB Red (PWM)
D4   RGB Green
D5   RGB Blue (PWM)
D6   LCD VO contrast (PWM, 125)
D7   LCD EN
D8   LCD D4
D9   LCD D5
D10  LCD D6
D11  LCD D7
D12  IR receiver
A2   LCD RS
A3   DHT11 data
A4   MPU-6050 SDA (hardware I2C)
A5   MPU-6050 SCL (hardware I2C)
```

### LCD Wiring

```
VSS → GND    VDD → 5V     VO  → D6 (PWM contrast)
RS  → A2     R/W → GND    E   → D7
D4  → D8     D5  → D9     D6  → D10    D7 → D11
A   → 5V     K   → GND
```

---

## Firmware

### State Machine

```mermaid
flowchart LR
    OFF["OFF"]:::idle
    ON["ON"]:::state
    CAL["CALIBRATING"]:::state
    READ["READING"]:::core
    SET["SETTINGS"]:::ui

    OFF  -- POWER  --> ON
    ON   -- CAL    --> CAL
    CAL  -- done   --> READ
    READ -- SELECT --> SET
    SET  -- SELECT --> READ
    READ -- POWER  --> OFF

    classDef idle  fill:#222222,stroke:#cccccc,stroke-width:2px,color:#ffffff;
    classDef state fill:#222222,stroke:#cccccc,stroke-width:2px,color:#ffffff;
    classDef core  fill:#222222,stroke:#cccccc,stroke-width:2px,color:#ffffff;
    classDef ui    fill:#222222,stroke:#cccccc,stroke-width:2px,color:#ffffff;
```

<table>
  <tr>
    <th>State</th>
    <th>LED</th>
    <th>Description</th>
    <th>Demonstration</th>
  </tr>
  <tr>
    <td><b>OFF</b></td>
    <td>Off</td>
    <td>Device sleeping, LCD blank</td>
    <td rowspan="3"><img src="https://github.com/user-attachments/assets/fe7c4ab7-d571-461d-a86b-a8592688a32e" width="300"></td>
  </tr>
  <tr>
    <td><b>ON</b></td>
    <td>White</td>
    <td>Boot screen, sensor check</td>
  </tr>
  <tr>
    <td><b>CALIBRATING</b></td>
    <td>Yellow</td>
    <td>5-second baseline capture for all three sensors</td>
  </tr>
  <tr>
    <td><b>READING</b></td>
    <td>Green / Orange / Red</td>
    <td>Live monitoring, 4Hz LCD refresh, alert evaluation</td>
    <td><img src="https://github.com/user-attachments/assets/4568dab2-90e2-4132-8a8d-ed8c6bcfbb9a" width="300"></td>
  </tr>
  <tr>
    <td><b>SETTINGS</b></td>
    <td>Purple</td>
    <td>Per-sensor tolerance adjustment via IR remote</td>
    <td><img src="https://github.com/user-attachments/assets/2f5ea66d-6ae1-4c5f-94aa-680b03e7e5a1" width="300"></td>
  </tr>
</table>

---

### RMS Engine

Accelerometer magnitude is computed from raw 16-bit I2C reads, scaled to g-force:

$$g_x = \frac{a_x}{16384}, \quad g_y = \frac{a_y}{16384}, \quad g_z = \frac{a_z}{16384}$$

$$|a| = \sqrt{g_x^2 + g_y^2 + g_z^2}$$

Rolling RMS over a 50-sample circular buffer:

$$\text{RMS} = \sqrt{\frac{1}{N} \sum_{i=0}^{N-1} a_i^2}$$

---

### Alert Logic

Each sensor is evaluated independently against its calibrated baseline. A sensor must exceed its threshold continuously for 1.5 seconds before the alert fires — this cooldown prevents noise spikes from triggering false alarms. Recovery is immediate with no cooldown.

$$\delta = \text{RMS}_\text{current} - \text{baseline}$$

$$\text{state} = \begin{cases} \text{ALERT} & \delta \geq \text{alert threshold} \\ \text{WARNING} & \delta \geq \text{warning threshold} \\ \text{NORMAL} & \text{otherwise} \end{cases}$$

---

### IR Remote

| Button | READING | SETTINGS |
|---|---|---|
| POWER | Toggle on/off | Toggle on/off |
| CAL | Start calibration | — |
| SELECT | Enter settings for current page | Exit and save |
| LEFT / RIGHT | Scroll screens | Decrease / increase tolerance |
| RESET | Clear all active alerts | Clear all active alerts |

Settings are accessible from any sensor screen without interrupting monitoring or requiring recalibration.

---

### LCD Screens

| Page | Line 1 | Line 2 |
|---|---|---|
| Health | `Health: X%` | `Cond: NORMAL` |
| Vibration | `VIB  Xg` | `BASE Xg` |
| Temperature | `TEMP  XX.XF` | `BASE  XX.XF` |
| Humidity | `HUM   XX.X%` | `BASE  XX.X%` |

---

### Serial Output

Emitted at 50Hz during READING. Format:

```
timestamp, rms*1000, vib_base*1000, temp_c, temp_base, humidity, hum_base, uptime_s
```

Vibration values are transmitted as integers scaled by 1000 to preserve three decimal places without floating point formatting overhead on the microcontroller.

---

## Python Visualizer

A companion script reads the serial stream and plots all three sensors live against their calibrated baselines in a dark-themed matplotlib window.

```
pip install pyserial matplotlib
python vibration_plotter.py
```

Set `PORT` at the top of the script to match the Arduino's COM port, ensure the PlatformIO Serial Monitor is closed, then power on and calibrate the device — the plot will begin drawing automatically once the system enters READING state.

![MHM vid (1)](https://github.com/user-attachments/assets/97b59ac3-a3b7-421e-b3d1-3df408889e85)

---

## V1 → V2

The first version of this project used three physical buttons and two potentiometers for input, mounted on an 830-point breadboard. V2 replaced all of that with a single IR remote, which eliminated the wiring complexity and reduced the breadboard footprint to 160 points. Input handling moved from polling analog pins to a proper state machine with dedicated IR command codes, and the settings system went from a hold-scroll gesture on a potentiometer to a dedicated SETTINGS state accessible from any monitoring screen without interrupting the live data stream.

---

## What's Next

**V3** — ESP32 with WiFi, MQTT telemetry, live web dashboard, and multi-machine aggregation.
