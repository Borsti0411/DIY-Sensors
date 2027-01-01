# Specification

Requirements as agreed while building the sensor.

## Function
- The device is called "DIY-Sensor" in the setup (access point "DIY-Sensor-XXXX").
- Reports go either to an MQTT broker or to a webhook chosen from a dropdown: Telegram, Discord, Pushover, ntfy or a universal webhook. Readable messages in the setup language; the device name is the sender (Discord) or title (Pushover, ntfy), or leads in bold (Telegram). The universal webhook has method, format, one extra header and a body template with variables. HTTPS certificates are verified. Heartbeat messages are optional for webhooks.
- Detect whether a window or door is open or closed with a reed changeover switch (SPDT) and report every change to an MQTT broker.
- Publish one retained JSON message per change to a per-device topic (e.g. `contacts/<device>`), so several sensors can be subscribed with one wildcard.
- The JSON contains: device name, state as text and as boolean, battery voltage in mV, Wi-Fi RSSI, wake-up reason, boot counter, time awake in ms.
- Detect after every reset whether a reed changeover contact (D2 driven vs. floating) and/or an I²C climate sensor (SCD41 with CO₂, SHT4x, SHT3x, AHT20, BME280, BMP280 on D4/D5) is connected, and report only what is present. Without humidity (or CO₂) the value is `-1`. BME280 / BMP280 also report air pressure. Adjustable lower and upper limits per quantity (temperature, humidity, pressure, CO₂) with hysteresis; webhooks then only notify on limit changes, MQTT gets every measurement plus the active alarms. Temperature unit °C or °F for messages and the setup page. The SCD41 is run power-cycled (wake up, discard the first single shot, power down) to save battery. Also detect a battery voltage divider on D1. With a climate sensor, or with only the battery measurement (battery monitor), measure and send at an adjustable interval (default 60 min), which also serves as heartbeat.
- Send a heartbeat at least every few hours (configurable) so a dead sensor can be detected.

## Power
- Battery powered (1S LiPo on the XIAO BAT pads) and optimised for long battery life.
- Deep sleep between events; wake up on a reed change (level-triggered, no change may be lost) and on the heartbeat timer.
- No pull-up current through the reed contact in either state (changeover switch drives the pin).
- Remember Wi-Fi channel and BSSID across deep sleep for fast reconnects; use a static IP.
- Measure battery voltage through a 2 × 1 MΩ divider on D1, averaged over 8 readings, before Wi-Fi starts.

## Maintenance
- Stay awake for firmware updates while connected to a PC over USB, and for a short time after a reset.
- While awake in maintenance mode, keep watching the reed contact and publish changes immediately.
- Blink the user LED while in maintenance mode.

## Project
- Private settings (Wi-Fi, MQTT credentials, IP, topic) must not be committed or compiled in: they are entered in a setup portal (own access point + web form) and stored in flash, so one firmware binary works for everyone.
- The setup portal opens automatically when unconfigured, and on demand after a reset via the B button.
- The setup access point is WPA2-protected (default password, changeable in the portal).
- The portal offers English and German (switch at the top, English default, choice remembered).
- The portal can test the Wi-Fi and MQTT connection before saving and explains what failed.
- The portal is a step-by-step assistant (Wi-Fi with network list, IP, MQTT, device, setup Wi-Fi, summary with test and save), works on phones and in dark mode.
- 3D-printable enclosure with rounded corners and a snap-fit lid, room for the XIAO, a 502530 or 802030 LiPo (max. 102530) and the reed glass tube inside; matching magnet holder(s) for a 10 × 3 mm disc magnet, including variants where the magnet is inserted from outside. A longer variant has a separate, ventilated chamber for a climate sensor, separated from XIAO and battery by a partition. Both boxes have a wall mount with countersunk screw holes that they snap into at the top and bottom; it covers the USB-C socket and lets the box be taken out for charging. Only the finished STL files are part of the repository.
