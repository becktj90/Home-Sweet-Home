# Home Sweet Home — ESP8266 sunset energy texter

Firmware for the **Adafruit Feather HUZZAH ESP8266** that lives on your home
WiFi, reads your **Tesla Powerwall** (or **SPAN panel**) locally, and **texts
you a daily energy summary at sunset**.

Example text you'll get:

```
Home Sweet Home - daily energy
2026-07-02
Solar made: 41.2 kWh
Home used:  28.7 kWh
Grid in:    3.1 kWh
Grid out:   14.9 kWh
Batt chg/dis: 12.4/9.8 kWh
Batt now: 86%
Self-powered: 89%
Net credit: $0.11
```

---

## How it works

1. On boot it joins your WiFi and syncs the clock over the internet (NTP).
2. Every minute it reads *lifetime* Watt-hour counters from the Powerwall
   Gateway / SPAN panel over your LAN.
3. It captures a **baseline** at local midnight, so "today's" numbers are just
   `now − midnight`. The baseline is saved to flash, so a reboot mid-day
   doesn't lose your running totals.
4. It computes **true sunset** for your latitude/longitude with the standard
   NOAA solar equations — no external service, works offline.
5. At sunset it sends the summary as an SMS through **Twilio**.

The board acts as the gateway: it talks to the Powerwall/SPAN locally and
reaches out to Twilio to deliver the message.

---

## What you need

- Adafruit Feather HUZZAH ESP8266 + a micro-USB cable
- Your Powerwall Gateway (or SPAN panel) on the same WiFi/LAN
- A free [Twilio](https://www.twilio.com/try-twilio) account (SID, auth token,
  and a Twilio phone number)

---

## 1. Install the toolchain (Arduino IDE)

1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. **File → Preferences → Additional Boards Manager URLs**, add:
   `https://arduino.esp8266.com/stable/package_esp8266com_index.json`
3. **Tools → Board → Boards Manager**, install **esp8266 by ESP8266 Community**.
4. **Tools → Board**, select **Adafruit Feather HUZZAH ESP8266**.
5. **Tools → Manage Libraries**, install **ArduinoJson** (by Benoit Blanchon).

> The Feather HUZZAH uses a CP2104 USB-serial chip. On most systems it just
> works; on older macOS/Windows you may need the SiLabs CP210x driver.

## 2. Configure

Open `home_sweet_home/config.h` and fill in:

- **WiFi** SSID + password.
- **DATA_SOURCE** — `SOURCE_POWERWALL` or `SOURCE_SPAN`.
- **Powerwall**: the Gateway's LAN IP, your local-API email + password. Set the
  password in the Tesla app under *Settings → Network → "Create Password"*, or
  on older gateways use the **last 5 characters of the Gateway serial** (printed
  inside the gateway door). Give the Gateway a **DHCP reservation** so its IP
  never changes.
- **SPAN** (if used): panel LAN IP, and a bearer token if your firmware needs
  one.
- **Twilio**: Account SID, Auth Token, your Twilio `From` number, your cell
  `To` number (E.164 format, e.g. `+15551234567`).
- **Location**: your latitude/longitude and POSIX **timezone** string (examples
  are in the file — they handle Daylight Saving automatically).
- **Rates**: your import/export $/kWh for the savings estimate.

## 3. Flash

1. Plug the board in, pick the serial port under **Tools → Port**.
2. Open `home_sweet_home/home_sweet_home.ino` and click **Upload**.
3. Open **Tools → Serial Monitor** at **115200 baud**. You should see it join
   WiFi, sync the clock, read the meter, and print the computed sunset time.

That's it — leave it powered (a USB charger is fine). It'll text you every day
at sunset.

---

## Notes, gotchas & tuning

- **Test without waiting for sunset:** temporarily set `SUNSET_OFFSET_MIN` to a
  large negative number (e.g. `-720`) so "sunset" lands before the current time
  and it sends on the next poll. Set it back to `0` afterward.
- **Powerwall 3:** newer PW3 gateways sometimes restrict the classic local API
  (`/api/meters/aggregates`) and expose data only through their own protocol.
  If login fails, confirm you can reach `https://<gateway-ip>/api/meters/aggregates`
  from a browser/curl on the same LAN. If your PW3 won't serve it, the
  cloud-based fallback in the repo root (`main.py`, using the NetZero API) is a
  reliable alternative that also covers PW3.
- **TLS on ESP8266:** the sketch uses `setInsecure()` (skips certificate
  validation) to keep memory use sane on the ESP8266. Traffic is still
  encrypted; it just isn't verifying the cert. Fine for a LAN gateway + Twilio.
- **SPAN limitations:** SPAN's main meter reports grid import/export and
  whole-home consumption. It can only report *solar* separately if you have a
  dedicated solar circuit configured in the SPAN app; otherwise the "Solar
  made" line will read 0.
- **Prefer email instead of SMS?** Twilio can be swapped for an email-to-SMS
  gateway or an HTTP push service by replacing `sendSMS()`. The repo root also
  contains an email version that runs in the cloud on GitHub Actions.
