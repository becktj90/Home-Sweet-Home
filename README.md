# Home-Sweet-Home

A daily solar/home **energy report** for a house with a Tesla Powerwall (or
SPAN panel). Two ways to run it — pick the one you want:

## 1. On the microcontroller  ← what you asked for
`firmware/` — Arduino firmware for the **Adafruit Feather HUZZAH ESP8266**.
It sits on your home WiFi, reads the Powerwall/SPAN locally, and **texts you a
summary at sunset** via Twilio. No cloud service needed; the board is the
gateway. See **[firmware/README.md](firmware/README.md)** for wiring, config,
and flashing.

## 2. In the cloud (no hardware)
The Python files in the repo root (`main.py`, `report.py`, `emailer.py`, …) do
the same thing as a scheduled job on **GitHub Actions**, pulling from the
[NetZero](https://netzero.energy) cloud API and **emailing** the report with
SendGrid. This is a good fallback for Powerwall 3 gateways that lock down the
local API. Configure the repo secrets referenced in
`.github/workflows/daily-report.yml`.

Both produce the same kind of report: solar produced, home used, grid
import/export, battery charge/discharge, self-powered %, and an estimated $
credit/cost for the day.
