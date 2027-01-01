# Context

Terms used in the code and in discussions about it.

- **Report** – everything one wake-up sends: contact state, climate readings, battery voltage, wake reason, boot counter (`Report` in `outputs.h`).
- **Delivery** – sending a report to the MQTT broker or a webhook, and the outcome (`deliver()`, `Delivery`).
- **Request rendering** – turning settings and a report into the exact HTTP request of a webhook: message texts, template variables, default bodies (`renderRequest()`). The setup page's preview uses the same rendering.
- **Wake cycle** – the decisions of one wake-up: why the sensor woke, whether there is something to send, how it sleeps again and when it retries (`wake_cycle.h`). Pure logic, tested on the PC.
- **Hardware** – what was detected after a reset: reed contact, climate sensor, battery measurement (`hardware.h`).
- **Climate driver** – one entry per climate sensor type with detection and reading; its capabilities (humidity, CO₂) are in `CLIMATE_INFO`.
- **Measures periodically** – the sensor wakes at the measurement interval: with a climate sensor, or as a pure battery monitor. Otherwise it only sends a heartbeat.
- **Limit / alarm** – a lower or upper value for a climate quantity; an alarm starts when a value crosses it and ends when it is back in range with a hysteresis (`alarms.h`). Only changes are events; webhooks with limits notify only on events.
- **Setting field** – one entry of the settings table (`SETTING_FIELDS`): flash key, name in the setup page, how a form sets it. Loading, saving, the page's state and the form go through it.
- **Setup portal** – the sensor's own access point with the setup assistant (`setup_portal.cpp`, page in `portal/index.html`).
