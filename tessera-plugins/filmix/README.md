# Filmix for Tessera

A native Filmix plugin for Tessera touch screens. The plugin id is `filmix`; this repository is the standalone source used by Tessera's **Add with a link** flow.

## What runs where

- Filmix sign-in, search, catalogue browsing, title/player-data requests, translations, series entries, quality parsing and stream URL resolution run on the JC4880P443 panel.
- The Filmix username and password are entered directly inside the full-screen Filmix card, using the panel keyboard. The password is masked. Credentials are held only in panel RAM for the sign-in flow; they are not written to ESP32 NVS or Home Assistant. The Filmix session cookie remains in panel RAM.
- Home Assistant stores the two credential helper values and is used to enumerate available `media_player` entities and send play, pause and stop actions. It does not perform Filmix authentication, search, catalogue access or stream resolution.
- Filmix HTTP requests and session cookies stay on the panel. No Filmix proxy or separate server is used.

## Set up

1. Open Tessera in Home Assistant and go to **Plugins**.
2. Choose **Add with a link**.
3. Enter `https://github.com/neos1234/Tessera-Cinema`.
4. Select the JC4880P443 screen and apply. Tessera builds the plugin into that screen's firmware.
5. Add the **Filmix** tile in the layout editor and tap it. In the full-screen card, enter your Filmix username and password, then press **Sign in**. The password is masked while typing. No Home Assistant credential helpers are required.

The plugin provides a Filmix launcher tile (`plugin:filmix.open`) and opens its full-screen card when tapped. The default branch is the installable plugin source. A tagged stable release should follow physical-device validation; until then the manifest remains marked `beta`.

## Compatibility and status

- Target: JC4880P443, portrait 480×800.
- Manifest API: `0.12`, the minimum API needed for JSON-object Home Assistant actions. Tessera release API `0.24` is compatible; no firmware API upgrade should be needed on a current release build.
- The matching firmware source branch `feature/panel-native-filmix` compiled successfully for JC4880P443 in GitHub Actions (run [46325358849](https://github.com/neos1234/homeassistant_espscreen/actions/runs/46325358849)). This confirms compilation only, not real-device login or playback.
- The Filmix website protocol, credentials flow and receiver compatibility still require testing on the physical panel and target media players.

## Security and privacy

Filmix username and password are entered in the Filmix card on the panel. The password is masked on screen. The credentials are used by the panel's native Filmix client and are not stored in Home Assistant or ESP32 NVS; the client clears its temporary credential and request-body buffers after starting the sign-in request. Session cookies and resolved stream URLs are kept in panel RAM. HTTPS requests are bounded and redirects are restricted to the same Filmix origin. Home Assistant is used only to enumerate available media players and send the selected playback/control actions. The selected media player receives the resolved stream URL when playback is started.

## Development

The component is in `components/filmix/`. Protocol helper tests are in `tests/test_filmix_protocol.cpp` and run in the repository's GitHub Actions workflow.

The native panel HTTP client is intentional for this project requirement: Filmix authentication and stream resolution must remain on the panel, not in Home Assistant. This differs from Tessera's usual plugin pattern in which network fetches are performed by the Home Assistant app; the code therefore needs to be built and tested against the target firmware, rather than represented as a normal manifest fetch.
