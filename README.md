# Group-2 — 5-Motor Industrial HMI Monitoring System

Repository for **Group-2** (used by Group-1 in the Fall '26 Embedded Software Design class)[cite: 5].

**Members:**
* Kasprzak, Erik
* Livingston, Shane
* Voll, Evan[cite: 5]

---

## Overview

A real-time web-based Human-Machine Interface (HMI) dashboard for monitoring a 5-motor system. A **Raspberry Pi Pico 2 W** handles local sensor reading, fault detection, OLED display updates, and hardware button controls, while a **Raspberry Pi 3** acts as a USB-to-Web bridge serving a live dashboard over the local network.

---

## Functional Specification – Group 2 (Motor Monitor)

* **Support Motor Monitoring Functions:**
  * Measurement of 2x Currents
  * Calculate Frequency & Phase Angle
  * Measurement of Temperature & Vibration
  * Monitor RPM & Direction of rotation
  * Support Real-Time Clock (RTC)
* **Detect Normal / Abnormal Operation:**
  * Stalled motor (Current present, but no Encoder output)
  * Over Current condition
  * Over Temperature
  * Excessive Vibration
* **Generate Operating Status:**
  * Normal / Alarm / E-Stop on Digital Output (DO)
* **Remote Reporting:**
  * Report status to:
    * Web HMI
    * Modbus TCP Client
    * OLED Display[cite: 4]
