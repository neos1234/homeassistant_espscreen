# Filmix for Tessera

This is the native Filmix plugin for Tessera screens. It is a separate Tessera plugin component (`components/filmix`), not the old board-specific screen and not the unrelated Cinema handoff scaffold.

## What runs where

- Filmix username/password login, session cookies, search, catalogue, title details, translations, playlists and quality selection run on the ESP32 panel.
- The password is entered on the panel, masked, passed to the login request and not saved in NVS or logged. The Filmix session remains in RAM.
- Home Assistant is used only to enumerate `media_player` entities and send `play_media`, pause and stop actions.
- The selected stream URL is handed directly to the chosen media player. No Filmix proxy or separate server is involved.

## Firmware dependency

The firmware's `smart_display` component provides the panel-local HTTPS transport and Filmix website client. The plugin registers the `filmix` card through Tessera's plugin API. The JC4880P443 checkout profile includes this component as a local external component for build validation; an installed plugin is built from this folder's `components` directory.

## Current development status

This is an initial native-plugin integration. The website protocol and client are still subject to live-site verification, and player compatibility must be checked on the actual receiver devices. A successful firmware build is not proof of successful Filmix login or playback.
## Privacy

Filmix receives the account credentials only for its sign-in request and receives the panel's requests for catalogue and playback data. The password is not stored by the plugin; session cookies and the selected stream URL remain in panel RAM. Home Assistant supplies its current entity-state list to the plugin, which keeps only available `media_player` entities; it receives the selected stream URL when playback is started. No Filmix credentials or session cookies are sent to Home Assistant.
