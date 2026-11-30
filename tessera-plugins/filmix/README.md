# Filmix for Tessera

A native Filmix plugin for Tessera touch screens. The plugin id is `filmix`; this repository is the standalone source used by Tessera's **Add with a link** flow.

## What runs where

- Filmix sign-in, search, catalogue browsing, title/player-data requests, translations, series entries, quality parsing and stream URL resolution run on the JC4880P443 panel.
- The Filmix username and password are entered in Tessera → Plugins → Filmix → Settings. These are native Tessera text settings backed by ESPHome template text entities. Changes are written to the Home Assistant helpers `input_text.filmix_username` and `input_text.filmix_password`; the password field uses password mode. Home Assistant is the durable source of credentials. The panel does not restore credentials from ESP32 NVS.
- Home Assistant stores the two credential helper values and is used to enumerate available `media_player` entities and send play, pause and stop actions. It does not perform Filmix authentication, search, catalogue access or stream resolution.
- Filmix HTTP requests and session cookies stay on the panel. No Filmix proxy or separate server is used.

## Set up

1. Create two Home Assistant Text helpers with these entity IDs: `input_text.filmix_username` (mode `text`, maximum 128 characters) and `input_text.filmix_password` (mode `password`, maximum 255 characters). For YAML configuration:

   ```yaml
   input_text:
     filmix_username:
       name: Filmix username
       max: 128
       mode: text
     filmix_password:
       name: Filmix password
       max: 255
       mode: password
   ```
2. Open Tessera in Home Assistant and go to **Plugins**.
3. Choose **Add with a link**.
4. Enter `https://github.com/neos1234/Tessera-Cinema`.
5. Select the JC4880P443 screen and apply. Tessera builds the plugin into that screen's firmware.
6. In **Plugins → Filmix → Settings**, enter the username and password, then press **Save and sign in**. The settings write to the Home Assistant helpers; the panel does not save credentials in NVS. Add the **Filmix** tile in the layout editor; tapping it opens the full-screen Filmix catalogue.

The plugin provides a Filmix launcher tile (`plugin:filmix.open`) and opens its full-screen card when tapped. The default branch is the installable plugin source. A tagged stable release should follow physical-device validation; until then the manifest remains marked `beta`.

## Compatibility and status

- Target: JC4880P443, portrait 480×800.
- Compatible credential settings use ESPHome `text.template`, `text_sensor.homeassistant` and the Home Assistant service action; the unsupported `text.homeassistant` platform is not used. This keeps the plugin compatible with ESPHome 2026.9.0.
- Manifest API: `0.12`, the minimum API needed for JSON-object Home Assistant actions. Tessera release API `0.24` is compatible; no firmware API upgrade should be needed on a current release build.
- The matching firmware source branch `feature/panel-native-filmix` compiled successfully for JC4880P443 in GitHub Actions (run [46325358849](https://github.com/neos1234/homeassistant_espscreen/actions/runs/46325358849)). This confirms compilation only, not real-device login or playback.
- The Filmix website protocol, credentials flow and receiver compatibility still require testing on the physical panel and target media players.

## Security and privacy

Credentials are stored in Home Assistant `input_text` helpers. The panel's template text entities explicitly use `restore_value: false`; they do not restore credentials from ESP32 NVS. When Tessera settings are changed, ESPHome calls `input_text.set_value` in Home Assistant; Home Assistant state is then mirrored back to the panel after connection. The password setting uses password mode, but Home Assistant administrators can access its state. The panel receives credentials when **Save and sign in** is pressed; no credential is written to ESP32 NVS. The HTTP client clears its temporary credential and request-body buffers after starting the sign-in request. Session cookies and resolved stream URLs are kept in panel RAM. HTTPS requests are bounded and redirects are restricted to the same Filmix origin. Home Assistant stores the credential helpers and receives media-player state enumeration plus the selected playback/control actions; it does not receive Filmix session cookies or perform Filmix requests.

The ESPHome device must be allowed to perform Home Assistant actions in its ESPHome integration settings for the credential helper updates to work. Filmix itself receives the sign-in credentials and subsequent requests from the panel. The selected media player receives the resolved stream URL when playback is started.

## Development

The component is in `components/filmix/`. Protocol helper tests are in `tests/test_filmix_protocol.cpp` and run in the repository's GitHub Actions workflow.

The native panel HTTP client is intentional for this project requirement: Filmix authentication and stream resolution must remain on the panel, not in Home Assistant. This differs from Tessera's usual plugin pattern in which network fetches are performed by the Home Assistant app; the code therefore needs to be built and tested against the target firmware, rather than represented as a normal manifest fetch.
