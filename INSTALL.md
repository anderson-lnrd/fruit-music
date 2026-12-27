# Fruit Music 0.8.1 · 6Mods Installer

## Install with 6Mods

For single-player on Windows x64. Use a port running the GTA VI 1.0.2.1 Xbox Series executable with VISE, Luau, texture support and Microsoft Edge WebView2. The reference setup uses VODKA and VISE 1.0.1. The radio plugins check the game build at startup.

1. Close the game. Under **Game folders** in 6Mods, select the VISE folder used by your port. It contains `vise.ini`, `plugins` and `scripts`. Install the VISE bundle first if needed.
2. Click **Install with 6Mods** on the mod page. To use a downloaded copy, select **Install an archive from this PC** and open the original ZIP.
3. Check the preview. The destination should be **VISE folder**, with `mods`, `plugins` and `scripts` together. Confirm **Install**. The included Phone Kit 0.3.0 uses `plugins/PhoneKit/phone-kit-host.exe` to display the app. It starts with Phone Kit.
4. Launch your usual port. Open Fruit Music on the phone, save a recognized song and select **Set as station playlist**. Tune to Fruit Music on the radio wheel.

**Already using Phone Kit?** This package shares the plugin, host, SDK and `scripts/phone_kit_runtime.luau` with other phone apps. Save a copy of custom changes first. If another mod manages a different runtime, resolve that conflict before confirming. Leave other apps and your saved playlists in place.

## Manual installation

Extract the ZIP and merge the contents of `bin` directly into the folder containing `vise.ini`. Check these paths relative to that folder.

- `plugins/fruit_station_planner.asi` and `plugins/fruit_radio_probe.asi`
- `plugins/phone-kit.asi` and `plugins/PhoneKit/phone-kit-host.exe`
- `scripts/fruit_music_radio.luau` and `scripts/phone_kit_runtime.luau`
- `scripts/phone_kit/apps/leonida/app.json` and `scripts/phone_kit/sdk/phone-kit.js`
- `mods/textures/fruit_music.dgtex`

VISE must provide `plugins/vise-luau.asi`, `scripts/lib/ui_kit_draw.luau` and `plugins/vise-textures.asi`. Keep a single active phone runtime. A missing station logo usually means the texture went to the game's separate mods folder. Check the textures directory in `vise.log`.


## Using the station

While the station controls are visible, press Home / End / Insert for previous track, next track and shuffle. The equivalent controller inputs are LT / RT / right stick click (L2 / R2 / R3). Edit `plugins/fruit_station_planner.asi.ini` with the game closed to change bindings. Phone navigation follows Phone Kit.

A pending song needs a match with a playable recording. If activation stalls, try a song identified live on a regular station and check the active playlist for the current character. A station change can take a moment. Other game builds and mods changing the same radio slots or the phone runtime may be incompatible.

## Removal and updates

Close the game and use **Uninstall** in the same 6Mods profile. The installer offers to restore the files it backed up. Keep the phone's storage and `scripts/.data` to preserve playlists. If another phone app still uses Phone Kit, check its runtime and SDK after removal. For manual removal, remove the Fruit Music plugins and INI, the texture, the radio bridge and the leonida app folder. Restore the previous Phone Kit files or remove the bundled Phone Kit only when no other app uses it.

## Instalação pelo 6Mods

1. Feche o jogo. Em **Game folders**, escolha a pasta do VISE que seu port usa. Ela contém `vise.ini`, `plugins` e `scripts`. O jogo precisa ser da versão 1.0.2.1 com VISE, Luau, suporte a texturas e WebView2. A configuração de referência usa VODKA e VISE 1.0.1.
2. Clique em **Install with 6Mods** na página ou use **Install an archive from this PC** e escolha o ZIP inteiro.
3. Confira se aparece **VISE folder** com as pastas `mods`, `plugins` e `scripts`. O Phone Kit 0.3.0 já vem incluído. O programa `phone-kit-host.exe` exibe o app no telefone. Se já usa outro app com Phone Kit, guarde suas personalizações do script compartilhado `scripts/phone_kit_runtime.luau` antes de confirmar **Install**.
4. Abra o telefone, salve uma música reconhecida, escolha **Definir como playlist da estação** e sintonize Fruit Music no rádio. A seleção da playlist define o conteúdo da estação.
5. Para remover, feche o jogo e use **Uninstall** no mesmo perfil. Confira se os demais apps ainda têm o Phone Kit. Preserve a pasta `scripts/.data` e o armazenamento do telefone para manter suas playlists.

Na instalação manual, mescle o conteúdo de `bin` com a pasta que contém `vise.ini`. A textura deve ficar em `mods/textures` dentro dessa pasta. Consulte os demais caminhos em **Manual installation**.

Com os controles da estação visíveis, use Home, End e Insert para voltar, avançar e alternar o modo aleatório. No controle, use LT, RT e clique no analógico direito (L2, R2 e R3).

## Source and dependencies

- [Phone Kit 0.3.0](https://github.com/dazacode/phone-kit/releases/tag/v0.3.0)
- [VISE](https://github.com/letilav0/VISE/releases)
- [WebView2](https://developer.microsoft.com/microsoft-edge/webview2/)

The ZIP includes the C++ sources in `bin/docs/FruitMusic/source`. For a rebuild, copy that directory's contents into an empty folder and add the files and the docs directory immediately under `bin/docs/FruitMusic`. Add `bin/INSTALL.md` at the root. Copy `bin/mods`, `bin/scripts` and `bin/plugins` under `runtime/`. Omit the three compiled plugins, the PhoneKit host directory and `scripts/phone_kit/sdk`. See README.md for the build command and the Phone Kit release required to reproduce the bundle.
