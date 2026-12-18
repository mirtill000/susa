// -----------------------------------------------------------------------------
//  web_portal.h - phone configuration and the pet's web page.
//
//  Setup mode (first boot, or "Configura" in the menu): the watch opens a
//  WPA2 access point "CavieBuddy-XXXX" whose password and QR code are shown on
//  screen; a captive portal asks for Wi-Fi, keys, the pet's name, language,
//  night window, reminders and an admin password.
//
//  Normal mode (on your Wi-Fi): http://caviebuddy.local (user "admin" + admin
//  password) shows stats, an SVG chart, the diary and memories, lets you edit
//  the settings and upload a new firmware (OTA). ArduinoOTA (espota) uses the
//  same password. Runs in its own task on core 0.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace portal {

bool begin(bool startInSetupMode);
void requestSetupMode();          // any task: open the access point
void onStationUp();               // AI task: Wi-Fi connected

bool apMode();
String apSsid();
String apPass();
String panelInfo();               // one line for `status` / the screen
int otaProgress();                // -1 = no update running, else 0..100

}  // namespace portal
