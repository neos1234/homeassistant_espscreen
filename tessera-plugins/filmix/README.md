# Filmix for Tessera

A native Filmix plugin for Tessera touch screens. The plugin id is `filmix`; this repository is the standalone source used by Tessera's **Add with a link** flow.

## What runs where

- Filmix sign-in, search, catalogue browsing, title/player-data requests, translations, series entries, quality parsing and stream URL resolution run on the JC4880P443 panel.
- The Filmix username and password are configured only in Home Assistant Tessera → **Screen Manager** → select the **Filmix** tile → right inspector: **Filmix username** and **Filmix password**. The password field is masked. Click **Save and send** to store the values in that tile's configuration.
- Tapping the Filmix tile starts sign-in automatically with its configured credentials and opens the catalogue. There is no login form or credential entry on the physical panel, no separate plugin settings page, and no Home Assistant `input_text` helpers.
- The panel keeps the configured values in runtime memory for the Filmix client. Credentials are not written to ESP32 NVS. Filmix session cookies and resolved stream URLs remain in panel RAM.
- Home Assistant is used only to enumerate available `media_player` entities and send play, pause and stop actions. It does not perform Filmix authentication, search, catalogue access or stream resolution.
- Filmix HTTP requests and session cookies stay on the panel. No Filmix proxy or separate server is used.

## Set up

1. Open Tessera in Home Assistant and go to **Plugins**.
2. Choose **Add with a link**.
3. Enter `https://github.com/neos1234/Tessera-Cinema`.
4. Select the JC4880P443 screen and apply. Tessera builds the plugin into that screen's firmware.
5. In **Screen Manager**, add the Filmix tile to the layout and select it.
6. In the right inspector, enter **Filmix username** and **Filmix password**, then click **Save and send**.
7. Tap the Filmix tile on the panel. It signs in automatically and opens the catalogue.

## Compatibility and status

- Target: JC4880P443, portrait 480×800.
- Manifest API: `0.12`, the minimum API needed for JSON-object Home Assistant actions. Tessera release API `0.24` is compatible; no firmware API upgrade should be needed on a current release build.
- The matching firmware source branch `feature/panel-native-filmix` is validated by its JC4880P443 GitHub Actions compile workflow. A successful compile confirms build compatibility only, not real-device login or playback.
- The Filmix website protocol, sign-in flow and receiver compatibility still require testing on the physical panel and target media players.

## Security and privacy

Credentials are part of the Filmix tile configuration in Screen Manager and are sent with the screen configuration. The password is masked in the editor. The panel does not persist credentials in ESP32 NVS and does not ask the user to type them on the physical display. The Filmix client clears temporary credential and request-body buffers after starting the sign-in request. Session cookies and resolved stream URLs are kept in panel RAM. HTTPS requests are bounded and redirects are restricted to the Filmix origin. Home Assistant is used only to enumerate available media players and send the selected playback/control actions. The selected media player receives the resolved stream URL when playback is started.

## Development

The component is in `components/filmix/`. Protocol helper tests are in `tests/test_filmix_protocol.cpp` and run in the repository's GitHub Actions workflow.

The native panel HTTP client is intentional for this project requirement: Filmix authentication and stream resolution remain on the panel, not in Home Assistant. This differs from Tessera's usual plugin pattern in which network fetches are performed by the Home Assistant app; the code therefore needs to be built and tested against the target firmware, rather than represented as a normal manifest fetch.
