# Changelog

## 0.1.10

- Configure Filmix credentials in the Filmix tile options in Screen Manager.
- Start Filmix sign-in automatically when the tile is opened.
- Remove credential entry from the physical panel and remove the separate plugin settings page.
- Mark the password tile option as secret so Screen Manager masks it.

## 0.1.8

- Add username and masked password fields with a sign-in button directly inside the full-screen Filmix card.
- Remove Home Assistant credential helpers and plugin-settings credential rows; credentials are used in panel RAM only.


## 0.1.7

- Fix Home Assistant credential mirroring by calling the ESPHome Text entity `publish_state()` API directly; remove the unavailable `text.template.publish` action.


## 0.1.6

- Replace the ESPHome 2026.10-only Home Assistant text platform with template text entities compatible with ESPHome 2026.9.
- Forward edits from Tessera plugin settings to Home Assistant input_text helpers and restore their values from Home Assistant after connection.
- Explicitly disable ESP32 NVS restoration for both credential fields.

## 0.1.5

- Use Home Assistant `input_text` helpers as the durable credential store.
- Mirror the helpers into Tessera plugin settings; keep credentials out of ESP32 NVS.
- Document the required username and password helpers.


## 0.1.4

- Moved Filmix username and password entry to Tessera plugin settings.
- Added a password-mode Home Assistant text entity and a Save and sign in action.
- Disabled ESP32 NVS restore for credential entities; removed the panel login form and its keyboard.


## 0.1.3

- Added a Filmix tile to the layout editor; tapping it opens the Filmix screen.
- Re-enable the sign-in button when a login request cannot be started.


## 0.1.2

- Fixed recursive keyboard dismissal handling.
- Added the missing localized keyboard confirmation label.
- Synced plugin metadata and documentation with the JC4880P443 firmware build.

## 0.1.1

- Lowered the required Tessera plugin API to 0.12 (the JSON-object action API), so release firmware API 0.24 can accept the plugin without a firmware upgrade.

## 0.1.0

- Initial standalone Filmix plugin repository for Tessera.
- Panel-side Filmix login, catalogue/search, title details, translations and quality selection.
- Home Assistant media-player discovery and playback handoff.
- Added protocol helper tests.
