# Fruit Music

Build a playlist on the in-game phone and listen to it on the **Fruit Music** radio station. Save the track playing on the radio, browse by artist or song, and choose a personal playlist for Jason or Lucia or share one between them.

<p align="center">
  <img src="docs/home.png" width="295" alt="Fruit Music identifying a track on the radio">
  &nbsp;
  <img src="docs/playlist.png" width="295" alt="A two-track playlist in the phone app">
</p>

*App previews rendered with Phone Kit and simulated radio data.*

## Play

[Installation and removal · English / Português](INSTALL.md) · [Credits](NOTICE.md)

This beta targets Windows x64, VODKA, GTA VI 1.0.2.1 in single-player, VISE 1.0.1 with Luau and texture support, WebView2 and Phone Kit 0.3.0. Install Phone Kit first and back up its runtime before applying the Fruit Music version. Use the release ZIP for installation.

1. Open the phone while a radio song is playing. Select **Add to playlist**, or browse the catalog.
2. Create or open a playlist. Choose **Set as station playlist** once the tracks are confirmed.
3. Tune to **Fruit Music**. Selecting the playlist assigns it to the station. The radio controls playback.

| Action | Keyboard | Xbox | PlayStation |
| --- | --- | --- | --- |
| Previous track | Home | LT | L2 |
| Next track | End | RT | R2 |
| Toggle shuffle | Insert | RS click | R3 |

The phone supports English, Brazilian Portuguese, Spanish, French and German. Playlists are stored locally. Fruit Music uses the recordings in the player's installation. Catalog entries can stay pending until the game resolves the track. The native plugins check the executable build before accessing the station. Other builds are outside this release's compatibility scope.

## Build the release

Install Visual Studio 2022 with Desktop development with C++, Windows SDK and CMake 3.24 or later. Open PowerShell in the repository root and run

```powershell
.\package.ps1
```

The script configures an x64 Release build, compiles both plugins, runs seven CTest checks and writes `dist/Fruit-Music-0.8.0.zip`. Build outputs stay under `build/`. The SDK header and controller sources are included under `third_party/`. Phone Kit and VISE are external runtime dependencies.

| Directory | Purpose |
| --- | --- |
| `native/` | Station registration, track lookup, playback controls and native tests |
| `runtime/scripts/` | Phone app, adapted Phone Kit runtime and radio bridge |
| `runtime/plugins/` | Default bindings and HUD placement |
| `runtime/mods/textures/` | Station wheel texture |
| `tests/` | Browser, JavaScript and Luau integration tests |
| `docs/` | App previews and station artwork |

## Test the phone and radio bridge

Use Node.js 22 or later, the Luau CLI, Chrome and the SDK from Phone Kit 0.3.0. In PowerShell set `PHONE_KIT_SDK` to the directory containing `phone-kit.js` and `phone-kit.css`. Set `LUAU` to the Luau executable if it is outside PATH.

```powershell
npm install --no-save --package-lock=false playwright-core
node tests/test-radio-ui.cjs
node tests/test-pilot.cjs
node tests/test-splash.cjs
node tests/test-phone.cjs playwright-core "C:/Program Files/Google/Chrome/Application/chrome.exe"
```

The bridge test uses synthetic song records. The browser test opens the actual interface using a simulated phone connection and saves screenshots in `build/screens/`. For an in-game check, start with two identified tracks, switch to a second playlist, tune to Fruit Music, try both directions and shuffle, then switch characters and reopen the phone.

## License

Fruit Music code is released under GPL-3.0 with the component notices in [NOTICE.md](NOTICE.md). Third-party licenses and attribution travel with the release. Fruit Music is an independent single-player modification. Game and brand names belong to their respective owners.
