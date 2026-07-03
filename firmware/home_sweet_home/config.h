// ============================================================================
//  Home Sweet Home - configuration
//  Copy this file's values and fill in your own. Nothing here is secret to
//  the code; just keep the file off the public internet if you commit tokens.
// ============================================================================
#pragma once

// ---- 1. Your home WiFi -----------------------------------------------------
#define WIFI_SSID       "YOUR_WIFI_NAME"
#define WIFI_PASSWORD   "YOUR_WIFI_PASSWORD"

// ---- 2. Where your energy data comes from ----------------------------------
// Pick ONE:
//   SOURCE_POWERWALL  -> Tesla Powerwall / Gateway local API (richest data:
//                        solar, home, grid, battery charge/discharge + %)
//   SOURCE_SPAN       -> SPAN smart panel local API (grid import/export +
//                        whole-home consumption; solar only if you have a
//                        dedicated solar circuit configured in the SPAN app)
#define SOURCE_POWERWALL 1
#define SOURCE_SPAN      2
#define DATA_SOURCE      SOURCE_POWERWALL

// ---- 2a. Tesla Powerwall / Gateway (if DATA_SOURCE == SOURCE_POWERWALL) -----
// Find the Gateway's IP in your router's client list (hostname "Tesla" /
// "TeslaGateway"), or use its .local name. Give it a DHCP reservation so the
// address never changes.
#define POWERWALL_HOST      "192.168.1.50"   // Gateway LAN IP
// Local-API login. "customer" is the standard account. The password is the
// one you set in the Tesla app under Settings > "Create Password" for the
// local network, OR (older gateways) the last 5 characters of the Gateway
// serial number printed inside the gateway door.
#define POWERWALL_EMAIL     "you@example.com"
#define POWERWALL_PASSWORD  "YOUR_GATEWAY_PASSWORD"

// ---- 2b. SPAN panel (if DATA_SOURCE == SOURCE_SPAN) ------------------------
#define SPAN_HOST           "192.168.1.60"   // SPAN panel LAN IP
// Some SPAN firmware needs a bearer token, some serve the local API openly.
// Leave "" to try without a token first. (See README for how to mint one.)
#define SPAN_BEARER_TOKEN   ""

// ---- 3. Text-message delivery (Twilio) -------------------------------------
// Free trial account works. From https://console.twilio.com :
//   Account SID + Auth Token from the dashboard, and a Twilio phone number.
#define TWILIO_ACCOUNT_SID  "ACxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
#define TWILIO_AUTH_TOKEN   "your_auth_token"
#define TWILIO_FROM         "+15551230000"   // your Twilio number
#define TWILIO_TO           "+15559876543"   // your cell phone

// ---- 4. Location & time (for the sunset calculation) -----------------------
// Your latitude/longitude (decimal degrees; West and South are negative).
// Look up at https://www.latlong.net . Example below ~ Denver, CO.
#define HOME_LATITUDE       39.7392
#define HOME_LONGITUDE     -104.9903
// POSIX timezone string (handles Daylight Saving automatically). Examples:
//   Pacific:  "PST8PDT,M3.2.0,M11.1.0"
//   Mountain: "MST7MDT,M3.2.0,M11.1.0"
//   Central:  "CST6CDT,M3.2.0,M11.1.0"
//   Eastern:  "EST5EDT,M3.2.0,M11.1.0"
#define TIMEZONE_POSIX      "MST7MDT,M3.2.0,M11.1.0"
// Send the text this many minutes after true sunset (0 = right at sunset).
#define SUNSET_OFFSET_MIN   0

// ---- 5. Electricity rates (for the $ estimate in the report) ---------------
#define IMPORT_RATE_PER_KWH  0.35   // what you pay to buy from the grid
#define EXPORT_RATE_PER_KWH  0.08   // what you're credited to sell back

// ---- 6. How often to poll the meter (seconds) ------------------------------
// 60s is plenty. We only need running totals + a reading at sunset.
#define POLL_INTERVAL_SEC    60
