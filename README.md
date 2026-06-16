# esp32-smart-relay-with-blynk-dashboard
# Smart Protection Relay

This project is an IoT-based power monitoring and protection relay system developed using the ESP32 microcontroller. The system measures grid parameters and provides protection by cutting the circuit when defined limits are exceeded or an anomaly is detected. It offers remote monitoring and control via the Blynk platform.

## Hardware Requirements

* ESP32 Development Board
* 2 x PZEM-004T v3.0 Modules (For main line and leakage current measurement)
* SSD1306 128x64 OLED Display
* 5V Relay Module

## Pin Connections

| Component | ESP32 Pin | Function |
| --- | --- | --- |
| Relay | GPIO 5 | Circuit Breaker Control |
| PZEM-004T (Main) RX | GPIO 26 | UART Receiver |
| PZEM-004T (Main) TX | GPIO 25 | UART Transmitter |
| PZEM-004T (Leakage) RX | GPIO 16 | UART Receiver |
| PZEM-004T (Leakage) TX | GPIO 17 | UART Transmitter |
| OLED SDA | Standard I2C (SDA) | Display Data |
| OLED SCL | Standard I2C (SCL) | Display Clock |

## Software Dependencies

The following libraries must be included in the project via the IDE used (Arduino IDE / PlatformIO):

* BlynkSimpleEsp32
* PZEM004Tv30
* Adafruit_GFX
* Adafruit_SSD1306

## Key Features

* **Multi-Core Processing (FreeRTOS):** Sensor reading and control operations run on Core 1; Wi-Fi communication and display updates run on Core 0.
* **Safety Limits:** Instantly shuts down the system in cases of overcurrent, overpower, high/low voltage, and leakage current.
* **Anomaly Detection:** Detects sudden unusual deviations in power and current values using the Exponential Moving Average (EMA) algorithm.
* **Auto Recovery:** In case of interruptions caused by a voltage error, the relay reactivates automatically if the voltage remains at normal levels for 60 seconds.
* **OLED Information Display:** Real-time measurement values, Wi-Fi status, and new limits set via the application can be monitored on the hardware.

## Blynk Virtual Pin Configuration

| Virtual Pin | Data Type | Function |
| --- | --- | --- |
| V0 | Integer | Relay Manual Control (0/1) |
| V1 | Float | Average Voltage (V) |
| V2 | Float | Average Current (A) |
| V3 | Float | Average Power (W) |
| V4 | Float | Maximum Power Limit |
| V5 | Float | Maximum Current Limit |
| V6 | Float | Minimum Voltage Limit |
| V7 | Float | Maximum Voltage Limit |
| V8 | Float | Maximum Leakage Current Limit |
| V9 | Float | Current Value at Alert Time |
| V10 | Float | Power Value at Alert Time |
| V11 | Float | Average Leakage Current (mA) |
| V12 | Integer | Relay Feedback Status |
| V13 | Integer | Anomaly Detection Mode Toggle (0/1) |

## Installation

1. Make the necessary hardware connections according to the pin table.
2. Install the libraries specified in the software dependencies in your development environment.
3. Change the `ssid` and `pass` variables in the source code according to your Wi-Fi network credentials.
4. Update the `BLYNK_TEMPLATE_ID`, `BLYNK_TEMPLATE_NAME`, and `BLYNK_AUTH_TOKEN` values with the parameters from your own Blynk project.
5. Compile the code and upload it to the ESP32 hardware.
