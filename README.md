# DIY-Sensors

**English** | [Deutsch](README.de.md)

Battery-powered DIY sensors built around a Seeed Studio XIAO ESP32C6 and a small LiPo: a window / door contact, a climate sensor (temperature, humidity, CO₂) or a battery monitor – one firmware, the connected parts are detected automatically. Reports go to an MQTT broker, to **Telegram**, **Discord**, **Pushover**, **ntfy** or any **webhook**. The sensor sleeps almost all the time and lasts many months on one charge.

<p align="center">
  <img src="docs/photos/sensor_finished_closed.jpg" alt="Finished window sensor, closed, with magnet holder" height="230">
  <img src="docs/photos/sensor_finished_open.jpg" alt="Opened: XIAO ESP32C6, 502530 LiPo and reed switch in its channel" height="230">
  <img src="docs/photos/sensor_electronics.jpg" alt="Electronics: XIAO, LiPo, reed changeover switch and battery voltage divider" height="230">
</p>
<p align="center"><em>Window / door sensor: closed with magnet holder · opened · the electronics before assembly</em></p>

- Wakes up instantly on every open/close, publishes a retained JSON message, goes back to deep sleep
- Sends a heartbeat every few hours so a dead sensor can be noticed
- If Wi-Fi or the broker is unreachable, retries after 1 min, then 2, 4, 8 … minutes up to the heartbeat interval
- No standby current through the reed contact (changeover switch, no pull-up)
- Fast Wi-Fi reconnect (remembered channel/BSSID + static IP) for long battery life
- Optional battery voltage measurement, also usable on its own as a battery monitor
- Optional climate sensor (SCD41, SHT4x, SHT3x, AHT20, BME280 or BMP280) for temperature and humidity, with the SCD41 also CO₂, with BME280 / BMP280 also air pressure
- Adjustable upper and lower limits for temperature, humidity, pressure and CO₂ with notifications; °C or °F
- Reed contact, climate sensor and battery measurement are **detected automatically**
- Setup portal: the sensor opens its own password-protected Wi-Fi access point with a web page (English / German) to enter Wi-Fi, MQTT and topic and to test the connection – no recompiling
- Maintenance mode: after a reset it stays awake while connected to a PC, so firmware updates need no button tricks
- 3D-printable enclosures with snap-fit lid and matching magnet holders, also with a ventilated chamber for climate sensors

## Hardware

| Part | Notes |
|---|---|
| Seeed Studio XIAO ESP32C6 | ~15 µA in deep sleep, built-in LiPo charger |
| Reed switch, SPDT (3 wires: COM / NO / NC) | glass tube approx. 3 × 15 mm |
| Neodymium disc magnet 10 × 3 mm | for the magnet holder |
| 1S LiPo 3.7 V | 502530, 802030, up to 102530 fit in the enclosure. **No LiFePO4** – the charger charges to 4.2 V |
| 2 × 1 MΩ resistor | optional, battery measurement |
| 100 nF ceramic capacitor | optional, steadier battery readings |
| I²C climate sensor | optional: SCD41 (CO₂, temperature, humidity), SHT40/SHT41 (e.g. GY-SHT41 board), SHT3x, AHT20, BME280 or BMP280 (no humidity) |

## Wiring

![Wiring diagram](docs/wiring.svg)

| Reed wire | XIAO pin |
|---|---|
| COM | D2 |
| NO (closed when the magnet is present) | GND |
| NC | 3V3 |

Check with a multimeter first: with the magnet in place, COM and NO must be connected. Wire colours differ between manufacturers.

Battery measurement: `BAT+ — 1 MΩ — D1 — 1 MΩ — GND`. Without the divider the battery measurement is left out automatically.

A 100 nF capacitor from D1 to GND is **optional**. The firmware already averages 8 readings, which is enough to warn before the battery runs empty; without the capacitor the values just scatter a little more (roughly ±50–100 mV). If you fit one, use a ceramic or film capacitor, not an electrolytic one – its leakage current would falsify the reading through the high-impedance divider.

Climate sensor (optional):

| Sensor board | XIAO pin |
|---|---|
| VIN / VCC | 3V3 |
| GND | GND |
| SDA | D4 |
| SCL | D5 |

### Automatic detection

After every reset (power-on, R button, flashing) the sensor checks what is connected and remembers it until the next reset:

- **Reed contact:** D2 is read once with the internal pull-down and once with the pull-up. A changeover reed always drives the pin, a free pin follows the resistors. So detection needs the 3-wire (SPDT) reed; a 2-wire reed is not recognised.
- **Climate sensor:** the I²C addresses 0x62 (SCD41), 0x44/0x45 (SHT4x, SHT3x), 0x38 (AHT20) and 0x76/0x77 (BME280/BMP280, told apart by their chip ID) are probed.
- **Battery measurement:** D1 is pulled briefly down and up and then measured. A free pin keeps the charge (reads near 0 V or 3.3 V), the divider pulls it straight back to half the battery voltage. If the board runs on USB without a battery, the charger voltage (about 4.2 V) can be detected as a battery.

With a climate sensor – or with only the battery measurement, as a battery monitor – the ESP also wakes up at the measurement interval (default 60 minutes, adjustable in the setup assistant) and sends temperature and humidity. These messages replace the heartbeat. Without a reed contact, no wake-up on the contact is armed. The setup assistant shows what was found, with current readings; the reed contact is shown live (updated every 250 ms), which helps to find the right magnet distance. If you add or remove hardware, press R afterwards.

### Limits and unit

With a climate sensor, the **device** step of the setup assistant also offers:

- **Temperature unit** °C or °F – for messages, the setup page and the limit fields. The JSON always contains `temp_c`, with °F additionally `temp_f`.
- **Limits for notifications:** a lower and an upper value for each quantity the sensor delivers (temperature, humidity, pressure, CO₂). Leave a field empty for no limit.

An alarm starts when a value goes above its upper or below its lower limit, and ends when it is back in range by a small margin (0.5 °C, 2 %, 1 hPa, 50 ppm), so a value hovering at the limit does not flap:

- **Webhooks:** with limits set, a measurement only sends a message when a limit is crossed – e.g. `⚠️ Bathroom: Humidity above 65 % · 🌡 22.4 °C · 💧 71 % · 🔋 3.98 V` – and again when it is fine (`🟢 … Humidity back to normal`). Contact changes are always reported. Without limits every measurement is sent, as before.
- **MQTT:** every measurement is still published. The JSON additionally contains `alarms` (the limits currently exceeded, e.g. `["humidity_high"]`) and `alarm_changed`.

If sending fails, the change is sent again with the next retry, so no alarm gets lost.

The LiPo is soldered to the **BAT+ / BAT−** pads on the back. Mind the polarity. A small JST-PH connector in between makes it easy to disconnect the battery later.

## Firmware

### Ready-made firmware

Two files are on the [Releases](https://github.com/Borsti0411/DIY-Sensors/releases) page. Flash them with the [Espressif web flasher](https://espressif.github.io/esptool-js/) (Chrome or Edge):

| File | Address | When |
|---|---|---|
| `DIY-Sensors-xiao_esp32c6.bin` | **0x0** | first installation: complete image with bootloader, partition table and app. **Erases the saved settings.** |
| `DIY-Sensors-xiao_esp32c6-update.bin` | **0x10000** | updating a sensor that already runs DIY-Sensors: only the app, **the settings are kept** |

1. Put the XIAO into bootloader mode (see below), click **Connect** and choose the COM port.
2. Enter the address from the table, select the file, click **Program**.
3. Press **R**. After a first installation the sensor starts in setup mode (the LED stays on); after an update it continues with its settings.

The firmware uses the `huge_app` partition table (3 MB app, no over-the-air updates). Uploading from PlatformIO also keeps the settings.

### Building it yourself

Built with [pioarduino](https://github.com/pioarduino/platform-espressif32) (PlatformIO fork with Arduino-ESP32 core 3.x) in VS Code.

1. Install the **pioarduino IDE** extension in VS Code. Do not install the regular *PlatformIO IDE* extension at the same time – both share `~/.platformio` and break each other.
2. Open the project folder, build and upload.

Pins, timings and debug output are at the top of `src/main.cpp`. Everything device-specific is entered in the setup portal.

### Setup mode

The sensor opens its own Wi-Fi access point **`DIY-Sensor-XXXX`** with a setup page. The default Wi-Fi password is **`diysensor`**; you can change it on the setup page.

- **automatically** on the first start, as long as nothing is configured
- **on demand:** press **R**, then press **B** while the LED flickers (within 3 s). Press R first – holding B *while* pressing R starts the ROM bootloader instead.

Connect your phone or laptop to `DIY-Sensor-XXXX`. The setup page usually opens by itself; otherwise open **http://192.168.4.1**.

A setup assistant guides you through six steps: **Wi-Fi** (tap your network in the list of networks nearby), **IP address** (automatic or fixed), **destination** (MQTT or webhook, see below), **device** name and heartbeat, **setup Wi-Fi** password (optional) and finally **check and save**.

![Setup assistant with MQTT: start with detected hardware, Wi-Fi, IP address, MQTT broker, device, test and save (example data)](docs/setup-mqtt.png)

- Switch the language with **ENG / DEU** at the top at any time without losing your input (English is the default; the choice is remembered).
- Each step checks its fields before you continue.
- The last page shows a summary with an **Edit** link per section. **Test connection** connects to your Wi-Fi and then checks the destination, and shows what worked – e.g. "network not found", "password wrong", "MQTT login rejected" or "chat not found". For MQTT it only checks the login; for webhooks it sends a test message. Your phone may lose the setup Wi-Fi for a moment during the test; the page continues by itself once it reconnects.
- Opening setup mode again shows the current settings: all fields are filled in with the saved values, so you only change what you need.
- **Save** stores everything and restarts the sensor. Saved passwords, tokens and secret webhook URLs are never shown – the field says "unchanged"; leave it empty to keep the saved value. Fields that may be empty (Wi-Fi and MQTT password, ntfy token, extra header) have a box to remove the saved value.
- The page follows the phone's light or dark mode.

The assistant is a single page in `portal/index.html`. `tools/embed_portal.py` compresses it into `src/portal_page.h` automatically before every build.

Forgot the setup Wi-Fi password? Erase the flash (**Erase Flash** in the web flasher) and flash the firmware again – all settings are reset.

The LED stays on while setup mode is active. After 10 minutes without use the portal closes; an unconfigured sensor then sleeps until the next reset. Settings are stored in the ESP's flash and survive empty batteries and firmware updates with the update file or from PlatformIO (the complete image for address 0x0 erases them).

### Uploading firmware

- **Maintenance mode:** plug the sensor into a PC and press **R**. After a reset it waits up to 5 s for the PC to recognise it and then stays awake for as long as the USB data connection is present; the user LED blinks. Upload as usual. Without a PC (or on a plain charger) it goes back to sleep. Normal wake-ups (reed, heartbeat, retry) skip this check to save battery.
- **Bootloader mode** (always works, e.g. the first time): hold **B**, press and release **R**, keep holding **B** for one more second, then release. The COM port must stay visible in the device manager. Close any open serial monitor before uploading.

Set `DEBUG = true` to see log output in the serial monitor (115200 baud).

## Destinations

Choose in the setup assistant where the sensor reports to.

### MQTT

One retained JSON message per event on the configured topic:

```json
{"device":"window-kitchen","state":"open","open":true,"bat_mv":3980,"rssi":-64,"wake":"reed","boot":15,"awake_ms":870}
```

With a climate sensor, or with a climate sensor only:

```json
{"device":"bathroom","state":"closed","open":false,"temp_c":21.53,"humidity":45.2,"sensor":"SHT4x","bat_mv":3980,"rssi":-64,"wake":"measure","boot":16,"awake_ms":910}
{"device":"hallway","temp_c":19.80,"humidity":-1,"sensor":"BMP280","bat_mv":4105,"rssi":-61,"wake":"measure","boot":3,"awake_ms":880}
```

| Field | Meaning |
|---|---|
| `state` / `open` | contact state as text and as boolean. Missing without a reed contact |
| `temp_c` / `humidity` / `sensor` | temperature in °C, relative humidity in % and sensor type. Only with a climate sensor; `humidity` is `-1` if the sensor cannot measure humidity (BMP280) |
| `co2_ppm` | CO₂ in ppm, only with the SCD41 |
| `pressure_hpa` | air pressure in hPa, only with BME280 / BMP280 |
| `temp_f` | temperature in °F, only if °F is chosen |
| `alarms` / `alarm_changed` | limits currently exceeded (`temp_high`, `temp_low`, `humidity_high`, `pressure_low`, `co2_high`, …) and whether that changed with this message. Only if limits are set |
| `bat_mv` | battery voltage in mV (`-1` without battery measurement). While charging it reads slightly high |
| `rssi` | Wi-Fi signal strength |
| `wake` | `reed` (contact changed), `measure` (measurement interval with climate sensor or battery monitor), `heartbeat` (timer), `retry` (resending after a failed attempt) or `reset` (power-on / reset button / flashing) |
| `boot` | wake-ups since the last reset. Jumps back to 1 after a reset or brown-out – a hint that the battery is nearly empty. Gaps mean a message got lost |
| `awake_ms` | time awake for this message. Large values in maintenance mode are normal |

Give every sensor its own topic below a common prefix (e.g. `contacts/window-kitchen`, `contacts/front-door`) and subscribe to `contacts/#` in Node-RED or any other client. The device name may contain umlauts and spaces (e.g. `Haustür oben`); the MQTT client ID is derived from it as plain ASCII (`Haustuer-oben`). Give every sensor a different name, otherwise the broker keeps disconnecting them.

### Webhook

Pick the service from the dropdown in the setup assistant:

| Service | What you enter | What the sensor sends |
|---|---|---|
| **Telegram** | bot token (from @BotFather) and chat ID | `🔓 **Front door**: opened · 🔋 3.98 V` – the device name in bold, as a bot cannot change its sender name |
| **Discord** | webhook URL | `🔓 opened · 🔋 3.98 V` with the **device name as sender** |
| **Pushover** | application API token and user key | push notification, **device name as title** |
| **ntfy** | server (default `https://ntfy.sh`), topic, optional access token | push notification, **device name as title** |
| **Universal webhook** | URL, method, format, optional header and body template | your own request, see below |

- Messages are written in the language chosen in the setup assistant. The device name may contain any characters, e.g. `Haustür`.
- Heartbeat messages are optional for webhooks (off by default), so you do not get a notification every few hours. When they are off, the sensor does not even switch on Wi-Fi at the heartbeat, which saves battery – but you will not notice if it stops working.
- HTTPS certificates are checked against the Mozilla root certificate list built into the ESP-IDF, so the sensor only talks to the genuine server.
- An HTTPS request takes longer than MQTT (about 1–2 s more awake time per message), so expect roughly a third less battery life with HTTPS webhooks.
- On ntfy.sh anyone who knows a topic name can read it – choose a hard-to-guess one.

#### Universal webhook

| Setting | Options |
|---|---|
| Method | `POST`, `PUT` or `GET` (no body) |
| Format | `JSON`, `Form` (`application/x-www-form-urlencoded`) or `Text` |
| Extra header | one header as `Name: value`, e.g. `Authorization: Bearer …` |
| Body template | free text with variables; empty = default body (the MQTT JSON, form fields, or the message text) |

Variables work in the URL and in the body template. Values are encoded to fit where they are used: JSON-escaped in a JSON body (put quotes around text values yourself), URL-encoded in the URL and in form bodies.

| Variable | Example | Meaning |
|---|---|---|
| `{device}` | `front-door` | device name |
| `{state}` | `open` | `open`, `closed` or `none` without a reed contact |
| `{state_text}` | `opened` | state in the setup language |
| `{open}` | `true` | `true`, `false` or `null` without a reed contact |
| `{temp_c}` | `21.53` | temperature in °C, `null` without a climate sensor |
| `{humidity}` | `45.2` | relative humidity in %, `-1` if not measured |
| `{co2}` | `852` | CO₂ in ppm, `-1` without SCD41 |
| `{temp}` / `{unit}` | `71.24` / `°F` | temperature in the chosen unit and the unit |
| `{temp_f}` | `71.24` | temperature in °F, `null` without a climate sensor |
| `{pressure}` | `1013.2` | air pressure in hPa, `-1` without BME280 / BMP280 |
| `{alarms}` | `temp_high,co2_high` | limits currently exceeded, empty if none |
| `{alarm_text}` | `Temperature above 26 °C` | what just changed, empty if nothing |
| `{sensor}` | `SHT4x` | climate sensor type, empty without one |
| `{message}` | `🔓 front-door: opened · 🔋 3.98 V` | the full message text |
| `{battery_mv}` | `3981` | battery voltage in mV, `-1` without measurement |
| `{battery_v}` | `3.98` | battery voltage in V, `-1` without measurement |
| `{rssi}` | `-58` | Wi-Fi signal strength |
| `{wake}` | `reed` | `reed`, `measure`, `heartbeat`, `retry`, `reset` or `test` |
| `{boot}` | `15` | wake-ups since the last reset |

Example JSON template:

```json
{"sensor": "{device}", "state": "{state}", "text": "{message}", "battery": {battery_v}}
```

The setup assistant shows a live preview of the request with example values.

### Tests

The firmware's logic (wake cycle, settings, webhook preview) can be tested on the PC: `sh test/run.sh` (needs g++). Small stand-ins for the Arduino libraries are in `test/shim/`. Terms used in the code are explained in [CONTEXT.md](CONTEXT.md).

## Battery life

Rough estimate for the XIAO ESP32C6 (~15 µA sleep, ~1 s per message at ~90 mA, heartbeat every 6 h):

| Openings per day | 300 mAh | 500 mAh (102530) |
|---|---|---|
| 2 | ~13 months | ~2 years |
| 6 | ~10 months | ~1.5 years |
| 10 | ~8 months | ~14 months |
| 20 | ~5 months | ~9 months |

Each opening counts twice (open + close). A longer heartbeat interval saves a little more. With a climate sensor and hourly measurements there are 24 messages per day on top (about 0.1 ms reading time each, the Wi-Fi connection is what costs): expect roughly 6–8 months on 300 mAh and 10–13 months on 500 mAh at 2–6 openings per day. Every 2–3 hours is enough for most rooms.

The SCD41 needs far more energy: it is woken up for every measurement, measures twice (the first reading after waking is discarded, as Sensirion asks) and is powered down again – about 10 s, with peaks up to 175 mA, while the ESP waits in light sleep. With hourly measurements expect roughly 3–4 months on 300 mAh and 6–7 months on 500 mAh; every 2–3 hours helps a lot. Its automatic self-calibration assumes a reading every 5 minutes, so the firmware scales its periods to the measurement interval after a reset (stored in the sensor once, only when they change). Remove or cut the power LED on the sensor board if it has one. A LiPo is nearly empty below about 3500 mV.

## Enclosure

Ready-to-print STL files are in `enclosure/stl/`. There are two boxes: the small one for a contact sensor, and a longer one with a ventilated chamber for a climate sensor. Both use the same magnet holders, and each has a matching wall mount.

| File | Description |
|---|---|
| `sensor_base.stl` | 62 × 36 mm base: XIAO holder, USB-C opening, reed channel along the wall, battery bay, pry notch |
| `sensor_lid.stl` | snap-fit lid, print top side down |
| `sensor_base_climate.stl` | 94 × 36 mm base like the small one, plus a separate sensor chamber (30 × 32 mm inside) behind a partition, with vent slots in the side and end walls and ribs to put the sensor board on |
| `sensor_lid_climate.stl` | matching snap-fit lid with vent slots over the chamber, print top side down |
| `wall_mount.stl` | wall mount for the small box: two countersunk screw holes, one snap clip on each long side, closed end wall in front of the USB-C socket, open end for pulling the box out |
| `wall_mount_climate.stl` | the same for the climate box, with three screw holes; leaves the vent slots free |
| `magnet_holder_closed.stl` | magnet inserted from below, 1.2 mm wall towards the sensor |
| `magnet_holder_open.stl` | square pocket open towards the sensor |
| `magnet_holder_round.stl` | round pocket open towards the sensor |

Print in PLA or PETG, 0.2 mm layers, 3 perimeters, no supports. If the lid is too tight or too loose, scale it to 99.5 % or 100.5 % in X/Y.

Assembly tips:
- Fix the XIAO and the battery with double-sided foam tape or a dot of hot glue.
- Do not bend the reed wires right at the glass – keep at least 2 mm distance, or the glass seal cracks. Secure the reed in its channel with a dot of hot glue.
- Mount the sensor on the frame and the magnet holder on the sash, with the marker grooves facing each other. Test the switching distance (typically 5–8 mm) before sticking them down.
- Glue the magnet into the open holders flush with the surface.
- Wall mount: screw it on with 3.5–4 mm countersunk screws (e.g. 3.5 × 25 mm with wall plugs), with the long side horizontal so the clips sit at the top and bottom. Press the box in until both clips snap over the lid. To charge, pull the box out at the open end – if it is tight, push one clip outwards a little. Print with the plate down, no supports; PETG flexes more forgivingly than PLA.
- Climate box: stick the sensor board onto the ribs in the chamber with foam tape, so air can get underneath, and pass the four wires through the notch at the bottom of the partition. The partition keeps the warmth of the XIAO and the battery away from the sensor. Mount the box with the slots free, not right above a radiator and not in the sun. Boards up to about 26 × 20 mm fit (e.g. Adafruit SCD-41, GY-SHT41, BME280 boards).

## License

Copyright (c) 2027 Borsti0411.

This project – firmware, enclosure models, script and documentation – is licensed under
[CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/). See [LICENSE](LICENSE).

- ✅ You may use, copy, modify and share it.
- ✅ Credit **Borsti0411** and link to the original repository: https://github.com/Borsti0411/DIY-Sensors
- ✅ Share your changes under the same license.
- ❌ **No commercial use** without prior written permission. For commercial licensing, please open an issue or contact me via GitHub.
