# 5-Motor Industrial HMI Monitoring System

A real-time web-based Human-Machine Interface (HMI) dashboard for monitoring a 5-motor system. A **Raspberry Pi Pico 2 W** handles local sensor reading, OLED display updates, and hardware button controls, while a **Raspberry Pi 3** acts as a USB-to-Web bridge serving a live dashboard over the local network.

---

## System Architecture

```text
[ Sensors / OLED / Buttons ]
             │
             ▼
[ Raspberry Pi Pico 2 W ]  ──( USB Serial /dev/ttyACM0 @ 115200 baud )──▶  [ Raspberry Pi 3 (Flask Server) ]
   (displayMickey.c)                                                            ([http://192.168.0.203:5000](http://192.168.0.203:5000))
                                                                                           │
                                                                                           ▼
                                                                             [ Web Browser Dashboard ]