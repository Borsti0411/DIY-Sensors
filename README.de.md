# DIY-Sensors

[English](README.md) | **Deutsch**

Batteriebetriebene DIY-Sensoren mit einem Seeed Studio XIAO ESP32C6 und einem kleinen LiPo: Fenster- / Türkontakt, Klimasensor (Temperatur, Luftfeuchte, CO₂) oder Akku-Wächter – eine Firmware, die angeschlossenen Teile werden automatisch erkannt. Gemeldet wird an einen MQTT-Broker, an **Telegram**, **Discord**, **Pushover**, **ntfy** oder einen beliebigen **Webhook**. Der Sensor schläft fast die ganze Zeit und hält mit einer Akkuladung viele Monate.

<p align="center">
  <img src="docs/photos/sensor_finished_closed.jpg" alt="Fertiger Fenstersensor, geschlossen, mit Magnethalter" height="230">
  <img src="docs/photos/sensor_finished_open.jpg" alt="Geöffnet: XIAO ESP32C6, LiPo 502530 und Reed-Wechsler im Kanal" height="230">
  <img src="docs/photos/sensor_electronics.jpg" alt="Elektronik: XIAO, LiPo, Reed-Wechsler und Spannungsteiler für die Akkumessung" height="230">
</p>
<p align="center"><em>Fenster- / Türsensor: geschlossen mit Magnethalter · geöffnet · die Elektronik vor dem Einbau</em></p>

- Wacht bei jedem Öffnen und Schließen sofort auf, sendet eine retained JSON-Nachricht und schläft wieder ein
- Sendet alle paar Stunden ein Lebenszeichen, damit ein ausgefallener Sensor auffällt
- Ist WLAN oder Broker nicht erreichbar, versucht er es nach 1 Minute erneut, dann nach 2, 4, 8 … Minuten bis zum Lebenszeichen-Intervall
- Kein Ruhestrom über den Reedkontakt (Wechsler, kein Pull-up)
- Schnelles Wiederverbinden mit dem WLAN (gemerkter Kanal und BSSID, feste IP) für lange Akkulaufzeit
- Optionale Messung der Akkuspannung, auch allein als Akku-Wächter nutzbar
- Optionaler Klimasensor (SCD41, SHT4x, SHT3x, AHT20, BME280 oder BMP280) für Temperatur und Luftfeuchte, mit dem SCD41 auch CO₂, mit BME280 / BMP280 auch Luftdruck
- Einstellbare obere und untere Grenzwerte für Temperatur, Luftfeuchte, Luftdruck und CO₂ mit Benachrichtigung; °C oder °F
- Reedkontakt, Klimasensor und Akkumessung werden **automatisch erkannt**
- Einrichtungsportal: Der Sensor öffnet ein eigenes, passwortgeschütztes WLAN mit einer Webseite (Englisch / Deutsch), auf der du WLAN, MQTT und Topic einträgst und die Verbindung testest – ohne neu zu kompilieren
- Wartungsmodus: bleibt nach einem Reset wach, solange er am PC hängt, Firmware-Updates gehen also ohne Tastenkombination
- 3D-druckbare Gehäuse mit Rastdeckel und passenden Magnethaltern, auch mit belüfteter Kammer für Klimasensoren

## Hardware

| Bauteil | Hinweise |
|---|---|
| Seeed Studio XIAO ESP32C6 | ca. 15 µA im Deep Sleep, eingebauter LiPo-Lader |
| Reed-Wechsler, SPDT (3 Adern: COM / NO / NC) | Glasröhrchen ca. 3 × 15 mm |
| Neodym-Scheibenmagnet 10 × 3 mm | für den Magnethalter |
| 1S-LiPo 3,7 V | 502530, 802030, bis 102530 passen ins Gehäuse. **Kein LiFePO4** – der Lader lädt auf 4,2 V |
| 2 × 1-MΩ-Widerstand | optional, Akkumessung |
| 100-nF-Keramikkondensator | optional, ruhigere Akkuwerte |
| I²C-Klimasensor | optional: SCD41 (CO₂, Temperatur, Luftfeuchte), SHT40/SHT41 (z. B. GY-SHT41-Platine), SHT3x, AHT20, BME280 oder BMP280 (ohne Luftfeuchte) |

## Verdrahtung

![Schaltplan](docs/wiring.de.svg)

| Reed-Ader | XIAO-Pin |
|---|---|
| COM | D2 |
| NO (geschlossen, wenn der Magnet anliegt) | GND |
| NC | 3V3 |

Vorher mit dem Multimeter prüfen: Liegt der Magnet an, müssen COM und NO verbunden sein. Die Aderfarben unterscheiden sich je nach Hersteller.

Akkumessung: `BAT+ — 1 MΩ — D1 — 1 MΩ — GND`. Ohne Spannungsteiler wird die Akkumessung automatisch weggelassen.

Ein 100-nF-Kondensator von D1 nach GND ist **optional**. Die Firmware bildet ohnehin den Mittelwert aus 8 Messungen, das reicht für eine rechtzeitige Warnung vor leerem Akku. Ohne Kondensator streuen die Werte nur etwas mehr (etwa ±50–100 mV). Wenn du einen einbaust, nimm einen Keramik- oder Folienkondensator, keinen Elko – dessen Leckstrom würde die Messung über den hochohmigen Spannungsteiler verfälschen.

Klimasensor (optional):

| Sensorplatine | XIAO-Pin |
|---|---|
| VIN / VCC | 3V3 |
| GND | GND |
| SDA | D4 |
| SCL | D5 |

### Automatische Erkennung

Nach jedem Reset (Einschalten, Taste R, Flashen) prüft der Sensor, was angeschlossen ist, und merkt es sich bis zum nächsten Reset:

- **Reedkontakt:** D2 wird einmal mit internem Pull-down und einmal mit Pull-up gelesen. Ein Reed-Wechsler treibt den Pin immer, ein freier Pin folgt den Widerständen. Die Erkennung braucht deshalb den 3-adrigen Wechsler (SPDT); ein 2-poliger Reed wird nicht erkannt.
- **Klimasensor:** Die I²C-Adressen 0x62 (SCD41), 0x44/0x45 (SHT4x, SHT3x), 0x38 (AHT20) und 0x76/0x77 (BME280/BMP280, unterschieden an der Chip-ID) werden abgefragt.
- **Akkumessung:** D1 wird kurz nach unten und oben gezogen und dann gemessen. Ein freier Pin behält die Ladung (misst fast 0 V oder 3,3 V), der Spannungsteiler zieht ihn sofort auf die halbe Akkuspannung zurück. Läuft die Platine ohne Akku am USB, kann die Ladespannung (etwa 4,2 V) als Akku erkannt werden.

Mit Klimasensor – oder nur mit Akkumessung als Akku-Wächter – wacht der ESP zusätzlich im Messintervall auf (standardmäßig 60 Minuten, im Einrichtungsassistenten einstellbar) und sendet Temperatur und Luftfeuchte. Diese Meldungen ersetzen das Lebenszeichen. Ohne Reedkontakt wird kein Aufwecken über den Kontakt eingerichtet. Der Einrichtungsassistent zeigt, was gefunden wurde, mit aktuellen Messwerten; den Reedkontakt live (alle 250 ms aktualisiert), das hilft beim Einstellen des Magnetabstands. Wenn du Hardware hinzufügst oder entfernst, drück danach R.

### Grenzwerte und Einheit

Mit Klimasensor bietet der Schritt **Gerät** im Einrichtungsassistenten zusätzlich:

- **Temperatureinheit** °C oder °F – für Nachrichten, Einrichtungsseite und Grenzwert-Felder. Im JSON steht immer `temp_c`, bei °F zusätzlich `temp_f`.
- **Grenzwerte für Benachrichtigungen:** je ein unterer und ein oberer Wert für jede Größe, die der Sensor liefert (Temperatur, Luftfeuchte, Luftdruck, CO₂). Leer lassen = keine Grenze.

Ein Alarm beginnt, wenn ein Wert über die obere oder unter die untere Grenze geht, und endet, wenn er mit etwas Abstand wieder im Bereich ist (0,5 °C, 2 %, 1 hPa, 50 ppm). So springt ein Wert, der genau an der Grenze liegt, nicht ständig hin und her:

- **Webhooks:** Sind Grenzwerte gesetzt, kommt bei Messungen nur noch eine Nachricht, wenn eine Grenze überschritten wird – z. B. `⚠️ Bad: Luftfeuchte über 65 % · 🌡 22,4 °C · 💧 71 % · 🔋 3,98 V` – und wieder, wenn alles in Ordnung ist (`🟢 … Luftfeuchte wieder normal`). Kontaktänderungen werden immer gemeldet. Ohne Grenzwerte wird wie bisher jede Messung gesendet.
- **MQTT:** Jede Messung wird weiter gesendet. Im JSON stehen zusätzlich `alarms` (die gerade überschrittenen Grenzen, z. B. `["humidity_high"]`) und `alarm_changed`.

Schlägt das Senden fehl, wird die Änderung beim nächsten Versuch erneut gesendet, kein Alarm geht verloren.

Der LiPo wird auf der Rückseite an die Pads **BAT+ / BAT−** gelötet. Auf die Polarität achten. Ein kleiner JST-PH-Stecker dazwischen macht es später leicht, den Akku abzuklemmen.

## Firmware

### Fertige Firmware

Auf der Seite [Releases](https://github.com/Borsti0411/DIY-Sensors/releases) liegen zwei Dateien. Aufgespielt werden sie mit dem [Web-Flasher von Espressif](https://espressif.github.io/esptool-js/) (Chrome oder Edge):

| Datei | Adresse | Wann |
|---|---|---|
| `DIY-Sensors-xiao_esp32c6.bin` | **0x0** | Erstinstallation: komplettes Image mit Bootloader, Partitionstabelle und Programm. **Löscht die gespeicherten Einstellungen.** |
| `DIY-Sensors-xiao_esp32c6-update.bin` | **0x10000** | Update eines Sensors, auf dem DIY-Sensors schon läuft: nur das Programm, **die Einstellungen bleiben erhalten** |

1. XIAO in den Bootloader-Modus bringen (siehe unten), auf **Connect** klicken und den COM-Port wählen.
2. Die Adresse aus der Tabelle eintragen, die Datei auswählen und auf **Program** klicken.
3. **R** drücken. Nach einer Erstinstallation startet der Sensor im Einrichtungsmodus (die LED bleibt an), nach einem Update macht er mit seinen Einstellungen weiter.

Die Firmware nutzt die Partitionstabelle `huge_app` (3 MB Programm, keine Updates über das WLAN). Auch das Hochladen aus PlatformIO lässt die Einstellungen stehen.

### Selbst bauen

Gebaut mit [pioarduino](https://github.com/pioarduino/platform-espressif32) (PlatformIO-Fork mit Arduino-ESP32-Core 3.x) in VS Code.

1. In VS Code die Erweiterung **pioarduino IDE** installieren. Nicht gleichzeitig die normale Erweiterung *PlatformIO IDE* installieren – beide nutzen `~/.platformio` und stören sich gegenseitig.
2. Projektordner öffnen, bauen und hochladen.

Pins, Zeiten und Debug-Ausgabe stehen oben in `src/main.cpp`. Alles Gerätespezifische wird im Einrichtungsportal eingetragen.

### Einrichtungsmodus

Der Sensor öffnet ein eigenes WLAN **`DIY-Sensor-XXXX`** mit einer Einrichtungsseite. Das WLAN-Passwort ist anfangs **`diysensor`**; du kannst es auf der Einrichtungsseite ändern.

- **automatisch** beim ersten Start, solange nichts eingerichtet ist
- **bei Bedarf:** **R** drücken, dann **B** drücken, während die LED flackert (innerhalb von 3 s). Erst R, dann B – wer B *beim* Drücken von R festhält, landet im ROM-Bootloader.

Handy oder Laptop mit `DIY-Sensor-XXXX` verbinden. Die Einrichtungsseite öffnet sich meist von selbst, sonst **http://192.168.4.1** aufrufen.

Ein Einrichtungsassistent führt dich in sechs Schritten durch: **WLAN** (dein Netz in der Liste der Netze in der Nähe antippen), **IP-Adresse** (automatisch oder fest), **Ziel** (MQTT oder Webhook, siehe unten), **Gerät** mit Name und Lebenszeichen, **Einrichtungs-WLAN**-Passwort (optional) und zum Schluss **Prüfen und speichern**.

![Einrichtungsassistent mit MQTT: Start mit erkannter Hardware, WLAN, IP-Adresse, MQTT-Broker, Gerät, Testen und Speichern (Beispieldaten)](docs/setup-mqtt.de.png)

- Oben mit **ENG / DEU** jederzeit die Sprache wechseln, ohne dass Eingaben verloren gehen (Standard ist Englisch; die Wahl wird gespeichert).
- Jeder Schritt prüft seine Felder, bevor es weitergeht.
- Die letzte Seite zeigt eine Übersicht mit einem **Ändern**-Link pro Abschnitt. **Verbindung testen** verbindet sich mit deinem WLAN, prüft dann das Ziel und zeigt, was geklappt hat – z. B. „Netz nicht gefunden“, „Passwort falsch“, „MQTT-Login abgelehnt“ oder „Chat nicht gefunden“. Bei MQTT wird nur das Login geprüft, bei Webhooks wird eine Testnachricht gesendet. Während des Tests kann dein Handy kurz die Verbindung zum Einrichtungs-WLAN verlieren; die Seite macht von selbst weiter, sobald es wieder verbunden ist.
- Rufst du den Einrichtungsmodus erneut auf, sind alle Felder mit den gespeicherten Werten vorausgefüllt – du änderst nur, was nötig ist.
- **Speichern** übernimmt alles und startet den Sensor neu. Gespeicherte Passwörter, Tokens und geheime Webhook-Adressen werden nie angezeigt – im Feld steht „unverändert“; lässt du es leer, bleibt der gespeicherte Wert erhalten. Bei Feldern, die leer sein dürfen (WLAN- und MQTT-Passwort, ntfy-Token, Zusatz-Header), gibt es ein Häkchen zum Löschen.
- Die Seite richtet sich nach dem hellen oder dunklen Modus des Handys.

Der Assistent ist eine einzelne Seite in `portal/index.html`. `tools/embed_portal.py` packt sie vor jedem Build automatisch komprimiert in `src/portal_page.h`.

Passwort des Einrichtungs-WLANs vergessen? Den Flash löschen (**Erase Flash** im Web-Flasher) und die Firmware neu aufspielen – dann sind alle Einstellungen zurückgesetzt.

Die LED leuchtet, solange der Einrichtungsmodus aktiv ist. Nach 10 Minuten ohne Benutzung schließt sich das Portal; ein noch nicht eingerichteter Sensor schläft dann bis zum nächsten Reset. Die Einstellungen liegen im Flash des ESP und überstehen leere Akkus und Firmware-Updates mit der Update-Datei oder aus PlatformIO (das komplette Image für Adresse 0x0 löscht sie).

### Firmware hochladen

- **Wartungsmodus:** Sensor am PC einstecken und **R** drücken. Nach einem Reset wartet er bis zu 5 s, ob der PC ihn erkennt, und bleibt dann so lange wach, wie die USB-Datenverbindung besteht; die Benutzer-LED blinkt. Dann ganz normal hochladen. Ohne PC (oder an einem reinen Ladegerät) schläft er wieder ein. Beim normalen Aufwachen (Reed, Lebenszeichen, Retry) entfällt diese Prüfung, das spart Akku.
- **Bootloader-Modus** (klappt immer, z. B. beim ersten Mal): **B** gedrückt halten, **R** kurz drücken und loslassen, **B** noch eine Sekunde halten, dann loslassen. Der COM-Port muss im Geräte-Manager sichtbar bleiben. Einen offenen seriellen Monitor vor dem Hochladen schließen.

Mit `DEBUG = true` erscheinen Log-Ausgaben im seriellen Monitor (115200 Baud).

## Ziele

Im Einrichtungsassistenten wählst du, wohin der Sensor meldet.

### MQTT

Eine retained JSON-Nachricht pro Ereignis auf dem eingestellten Topic:

```json
{"device":"window-kitchen","state":"open","open":true,"bat_mv":3980,"rssi":-64,"wake":"reed","boot":15,"awake_ms":870}
```

Mit Klimasensor bzw. nur mit Klimasensor:

```json
{"device":"bad","state":"closed","open":false,"temp_c":21.53,"humidity":45.2,"sensor":"SHT4x","bat_mv":3980,"rssi":-64,"wake":"measure","boot":16,"awake_ms":910}
{"device":"flur","temp_c":19.80,"humidity":-1,"sensor":"BMP280","bat_mv":4105,"rssi":-61,"wake":"measure","boot":3,"awake_ms":880}
```

| Feld | Bedeutung |
|---|---|
| `state` / `open` | Kontaktzustand als Text und als Boolean. Fehlt ohne Reedkontakt |
| `temp_c` / `humidity` / `sensor` | Temperatur in °C, relative Luftfeuchte in % und Sensortyp. Nur mit Klimasensor; `humidity` ist `-1`, wenn der Sensor keine Luftfeuchte misst (BMP280) |
| `co2_ppm` | CO₂ in ppm, nur mit SCD41 |
| `pressure_hpa` | Luftdruck in hPa, nur mit BME280 / BMP280 |
| `temp_f` | Temperatur in °F, nur wenn °F gewählt ist |
| `alarms` / `alarm_changed` | gerade überschrittene Grenzen (`temp_high`, `temp_low`, `humidity_high`, `pressure_low`, `co2_high`, …) und ob sich das mit dieser Nachricht geändert hat. Nur wenn Grenzwerte gesetzt sind |
| `bat_mv` | Akkuspannung in mV (`-1` ohne Akkumessung). Beim Laden liegt der Wert etwas höher |
| `rssi` | WLAN-Signalstärke |
| `wake` | `reed` (Kontakt geändert), `measure` (Messintervall mit Klimasensor oder Akku-Wächter), `heartbeat` (Timer), `retry` (erneuter Versuch nach Fehlschlag) oder `reset` (Einschalten / Reset-Taste / Flashen) |
| `boot` | Aufwachvorgänge seit dem letzten Reset. Springt nach Reset oder Spannungseinbruch auf 1 zurück – ein Hinweis auf einen fast leeren Akku. Lücken bedeuten, dass eine Nachricht verloren ging |
| `awake_ms` | Wachzeit für diese Nachricht. Große Werte im Wartungsmodus sind normal |

Gib jedem Sensor ein eigenes Topic unter einem gemeinsamen Präfix (z. B. `contacts/window-kitchen`, `contacts/front-door`) und abonniere in Node-RED oder einem anderen Client `contacts/#`. Der Gerätename darf Umlaute und Leerzeichen enthalten (z. B. `Haustür oben`); die MQTT-Client-ID wird daraus als reines ASCII gebildet (`Haustuer-oben`). Gib jedem Sensor einen anderen Namen, sonst wirft der Broker sie gegenseitig raus.

### Webhook

Den Dienst wählst du im Einrichtungsassistenten aus dem Dropdown:

| Dienst | Was du einträgst | Was der Sensor sendet |
|---|---|---|
| **Telegram** | Bot-Token (von @BotFather) und Chat-ID | `🔓 **Haustür**: geöffnet · 🔋 3,98 V` – der Gerätename fett, weil ein Bot seinen Absendernamen nicht ändern kann |
| **Discord** | Webhook-URL | `🔓 geöffnet · 🔋 3,98 V` mit dem **Gerätenamen als Absender** |
| **Pushover** | Anwendungs-API-Token und User-Key | Push-Meldung, **Gerätename als Titel** |
| **ntfy** | Server (Standard `https://ntfy.sh`), Topic, optionaler Zugangstoken | Push-Meldung, **Gerätename als Titel** |
| **Universeller Webhook** | URL, Methode, Format, optionaler Header und Vorlage | eigene Anfrage, siehe unten |

- Die Nachrichten erscheinen in der Sprache, die im Assistenten gewählt ist. Der Gerätename darf beliebige Zeichen enthalten, z. B. `Haustür`.
- Lebenszeichen sind bei Webhooks optional (standardmäßig aus), damit du nicht alle paar Stunden eine Meldung bekommst. Sind sie aus, schaltet der Sensor beim Lebenszeichen gar nicht erst das WLAN ein und spart Akku – dafür merkst du nicht, wenn er ausfällt.
- HTTPS-Zertifikate werden gegen die Mozilla-Liste der Stammzertifikate geprüft, die im ESP-IDF eingebaut ist. Der Sensor spricht also nur mit dem echten Server.
- Eine HTTPS-Anfrage dauert länger als MQTT (etwa 1–2 s mehr Wachzeit pro Nachricht). Mit HTTPS-Webhooks hält der Akku deshalb grob ein Drittel kürzer.
- Auf ntfy.sh kann jeder ein Topic lesen, der seinen Namen kennt – wähle einen schwer zu erratenden.

#### Universeller Webhook

| Einstellung | Möglichkeiten |
|---|---|
| Methode | `POST`, `PUT` oder `GET` (ohne Inhalt) |
| Format | `JSON`, `Formular` (`application/x-www-form-urlencoded`) oder `Text` |
| Zusätzlicher Header | ein Header als `Name: Wert`, z. B. `Authorization: Bearer …` |
| Vorlage | freier Text mit Variablen; leer = Standardinhalt (das MQTT-JSON, Formularfelder oder der Nachrichtentext) |

Variablen funktionieren in der URL und in der Vorlage. Die Werte werden passend kodiert: im JSON-Inhalt JSON-maskiert (Anführungszeichen um Textwerte setzt du selbst), in der URL und im Formular URL-kodiert.

| Variable | Beispiel | Bedeutung |
|---|---|---|
| `{device}` | `haustuer` | Gerätename |
| `{state}` | `open` | `open`, `closed` oder `none` ohne Reedkontakt |
| `{state_text}` | `geöffnet` | Zustand in der Sprache des Assistenten |
| `{open}` | `true` | `true`, `false` oder `null` ohne Reedkontakt |
| `{temp_c}` | `21.53` | Temperatur in °C, `null` ohne Klimasensor |
| `{humidity}` | `45.2` | relative Luftfeuchte in %, `-1` wenn nicht gemessen |
| `{co2}` | `852` | CO₂ in ppm, `-1` ohne SCD41 |
| `{temp}` / `{unit}` | `21.80` / `°C` | Temperatur in der gewählten Einheit und die Einheit |
| `{temp_f}` | `71.24` | Temperatur in °F, `null` ohne Klimasensor |
| `{pressure}` | `1013.2` | Luftdruck in hPa, `-1` ohne BME280 / BMP280 |
| `{alarms}` | `temp_high,co2_high` | gerade überschrittene Grenzen, leer wenn keine |
| `{alarm_text}` | `Temperatur über 26 °C` | was sich gerade geändert hat, leer wenn nichts |
| `{sensor}` | `SHT4x` | Typ des Klimasensors, leer ohne |
| `{message}` | `🔓 Haustür: geöffnet · 🔋 3,98 V` | der komplette Nachrichtentext |
| `{battery_mv}` | `3981` | Akkuspannung in mV, `-1` ohne Messung |
| `{battery_v}` | `3.98` | Akkuspannung in V, `-1` ohne Messung |
| `{rssi}` | `-58` | WLAN-Signalstärke |
| `{wake}` | `reed` | `reed`, `measure`, `heartbeat`, `retry`, `reset` oder `test` |
| `{boot}` | `15` | Aufwachvorgänge seit dem letzten Reset |

Beispiel für eine JSON-Vorlage:

```json
{"sensor": "{device}", "state": "{state}", "text": "{message}", "battery": {battery_v}}
```

Der Einrichtungsassistent zeigt eine Live-Vorschau der Anfrage mit Beispielwerten.

### Tests

Die Logik der Firmware (Aufwachzyklus, Einstellungen, Webhook-Vorschau) lässt sich am PC testen: `sh test/run.sh` (braucht g++). Kleine Stellvertreter für die Arduino-Bibliotheken liegen in `test/shim/`. Die Begriffe im Code erklärt [CONTEXT.md](CONTEXT.md).

## Akkulaufzeit

Grobe Schätzung für den XIAO ESP32C6 (ca. 15 µA im Schlaf, ca. 1 s pro Nachricht bei ca. 90 mA, Lebenszeichen alle 6 h):

| Öffnungen pro Tag | 300 mAh | 500 mAh (102530) |
|---|---|---|
| 2 | ca. 13 Monate | ca. 2 Jahre |
| 6 | ca. 10 Monate | ca. 1,5 Jahre |
| 10 | ca. 8 Monate | ca. 14 Monate |
| 20 | ca. 5 Monate | ca. 9 Monate |

Jede Öffnung zählt doppelt (auf + zu). Ein längeres Lebenszeichen-Intervall spart noch etwas mehr. Mit Klimasensor und stündlicher Messung kommen 24 Meldungen pro Tag dazu (das Messen selbst dauert kaum Zeit, die WLAN-Verbindung kostet): rechne bei 2–6 Öffnungen pro Tag mit etwa 6–8 Monaten mit 300 mAh und 10–13 Monaten mit 500 mAh. Alle 2–3 Stunden reicht für die meisten Räume.

Der SCD41 braucht deutlich mehr Energie: Er wird für jede Messung aufgeweckt, misst zweimal (die erste Messung nach dem Aufwecken wird verworfen, wie Sensirion es verlangt) und wird danach wieder abgeschaltet – etwa 10 s mit Spitzen bis 175 mA, während der ESP im Light Sleep wartet. Bei stündlicher Messung rechne mit etwa 3–4 Monaten mit 300 mAh und 6–7 Monaten mit 500 mAh; alle 2–3 Stunden hilft viel. Seine automatische Selbstkalibrierung geht von einer Messung alle 5 Minuten aus, deshalb passt die Firmware deren Zeiträume nach einem Reset an das Messintervall an (wird nur bei einer Änderung einmal im Sensor gespeichert). Hat die Sensorplatine eine Power-LED, entfernen oder die Brücke auftrennen. Unter etwa 3500 mV ist ein LiPo fast leer.

## Gehäuse

Die fertigen STL-Dateien liegen in `enclosure/stl/`. Es gibt zwei Gehäuse: das kleine für einen Kontaktsensor und ein längeres mit belüfteter Kammer für einen Klimasensor. Beide passen zu denselben Magnethaltern, und für jedes gibt es einen passenden Wandhalter.

| Datei | Beschreibung |
|---|---|
| `sensor_base.stl` | 62 × 36 mm Unterteil: XIAO-Halter, USB-C-Öffnung, Reed-Kanal an der Wand, Akkufach, Hebelkerbe |
| `sensor_lid.stl` | Rastdeckel, mit der Oberseite nach unten drucken |
| `sensor_base_climate.stl` | 94 × 36 mm, Unterteil wie das kleine, dazu eine eigene Sensorkammer (innen 30 × 32 mm) hinter einer Trennwand, mit Lüftungsschlitzen in Seiten- und Stirnwand und Rippen als Auflage für die Sensorplatine |
| `sensor_lid_climate.stl` | passender Rastdeckel mit Lüftungsschlitzen über der Kammer, mit der Oberseite nach unten drucken |
| `wall_mount.stl` | Wandhalter für das kleine Gehäuse: zwei Senkbohrungen, je eine Rastklammer an den Längsseiten, geschlossene Stirnwand vor der USB-C-Buchse, offenes Ende zum Herausziehen |
| `wall_mount_climate.stl` | dasselbe für das Klimagehäuse, mit drei Schraublöchern; lässt die Lüftungsschlitze frei |
| `magnet_holder_closed.stl` | Magnet wird von unten eingesteckt, 1,2 mm Wand zum Sensor |
| `magnet_holder_open.stl` | eckige Tasche, zum Sensor hin offen |
| `magnet_holder_round.stl` | runde Tasche, zum Sensor hin offen |

In PLA oder PETG drucken, 0,2 mm Schichthöhe, 3 Wandlinien, keine Stützen. Sitzt der Deckel zu stramm oder zu locker, ihn in X/Y auf 99,5 % bzw. 100,5 % skalieren.

Tipps zum Zusammenbau:
- XIAO und Akku mit doppelseitigem Schaumklebeband oder einem Tropfen Heißkleber fixieren.
- Die Reed-Drähte nicht direkt am Glas biegen – mindestens 2 mm Abstand lassen, sonst bricht die Glasdurchführung. Den Reed mit einem Tropfen Heißkleber im Kanal sichern.
- Sensor an den Rahmen, Magnethalter an den Flügel, die Markierungsrillen gegenüber. Den Schaltabstand (typisch 5–8 mm) vor dem Ankleben testen.
- Den Magneten in den offenen Haltern bündig mit der Fläche einkleben.
- Wandhalter: mit 3,5–4-mm-Senkkopfschrauben anschrauben (z. B. 3,5 × 25 mm mit Dübeln), die lange Seite waagerecht, damit die Klammern oben und unten sitzen. Das Gehäuse eindrücken, bis beide Klammern über dem Deckel einrasten. Zum Laden das Gehäuse am offenen Ende herausziehen – sitzt es stramm, eine Klammer leicht nach außen drücken. Mit der Platte nach unten ohne Stützen drucken; PETG federt gutmütiger als PLA.
- Klimagehäuse: Die Sensorplatine mit Schaumklebeband auf die Rippen in der Kammer kleben, damit Luft darunter kommt, und die vier Drähte durch die Aussparung unten in der Trennwand führen. Die Trennwand hält die Wärme von XIAO und Akku vom Sensor fern. Das Gehäuse mit freien Schlitzen montieren, nicht direkt über der Heizung und nicht in der Sonne. Platinen bis etwa 26 × 20 mm passen (z. B. Adafruit SCD-41, GY-SHT41, BME280-Platinen).

## Lizenz

Copyright (c) 2027 Borsti0411.

Dieses Projekt – Firmware, Gehäusemodelle, Skript und Dokumentation – steht unter der Lizenz
[CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/deed.de). Siehe [LICENSE](LICENSE); rechtlich maßgeblich ist der englische Lizenztext dort.

- ✅ Du darfst es nutzen, kopieren, verändern und weitergeben.
- ✅ Nenne **Borsti0411** und verlinke das ursprüngliche Repository: https://github.com/Borsti0411/DIY-Sensors
- ✅ Gib Änderungen unter derselben Lizenz weiter.
- ❌ **Keine kommerzielle Nutzung** ohne vorherige schriftliche Erlaubnis. Für eine kommerzielle Lizenz bitte ein Issue eröffnen oder mich über GitHub kontaktieren.
