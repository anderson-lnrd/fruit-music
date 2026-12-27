# Fruit Music 0.8.0 · Installation

For Windows x64, GTA VI 1.0.2.1 (Xbox Series build on VODKA), single-player. Use VISE 1.0.1 with Luau, the scripts/lib/ui_kit_draw.luau library and vise-textures.asi, plus Microsoft Edge WebView2 and Phone Kit 0.3.0.

1. Close the game. Open the runner folder containing vise.ini, plugins and scripts.
2. Install Phone Kit 0.3.0 first. Open dazacode.phone-kit from the Phone Kit release and merge its plugins and scripts folders into the runner. Confirm plugins/phone-kit.asi, plugins/PhoneKit/phone-kit-host.exe and scripts/phone_kit/sdk/phone-kit.js exist.
3. Back up scripts/phone_kit_runtime.luau outside the runner. Keep a copy of your scripts/.data folder and any existing Fruit Music files. A custom Phone Kit runtime will need its changes merged manually.
4. Extract Fruit-Music-0.8.0.zip. Copy plugins, scripts and mods into the same runner folder. Merge the folders and use the supplied phone_kit_runtime.luau. Keep only one active copy of the runtime. The final paths include plugins/fruit_station_planner.asi and scripts/phone_kit/apps/leonida/app.json.
5. Start the game, open the phone and select Fruit Music. Add a confirmed radio song to a playlist. Choose “Set as station playlist” and tune to Fruit Music on the radio.

## Using the station

While the station controls are visible, press Home / End / Insert for previous track, next track and shuffle. The equivalent controller inputs are LT / RT / right stick click (L2 / R2 / R3). Edit `plugins/fruit_station_planner.asi.ini` with the game closed to change bindings. Phone navigation follows Phone Kit.

A pending song needs a match with a playable recording. If activation stalls, try a song identified live on a regular station and check the active playlist for the current character. A station change can take a moment. Other game builds and mods changing the same radio slots or the phone runtime may be incompatible.

## Removal

Close the game. Remove `plugins/fruit_radio_probe.asi` and `plugins/fruit_station_planner.asi`, `plugins/fruit_station_planner.asi.ini`, `mods/textures/fruit_music.dgtex`, `scripts/fruit_music_radio.luau` and `scripts/phone_kit/apps/leonida`. Restore the backed-up Phone Kit runtime. Leave shared dependencies and storage in place to keep your other apps and playlists.

## Instalação em português

1. Feche o jogo. Abra a pasta do VODKA com `vise.ini`. Confira a versão 1.0.2.1 do jogo, o VISE 1.0.1, Luau com `scripts/lib/ui_kit_draw.luau`, `vise-textures.asi` e o WebView2.
2. Instale primeiro o Phone Kit 0.3.0. Copie as pastas `plugins` e `scripts` de dentro de `dazacode.phone-kit` para a pasta do VODKA. Mantenha o plugin, o host e o SDK juntos.
3. Guarde uma cópia de `scripts/phone_kit_runtime.luau`, de `scripts/.data` e de qualquer versão anterior do Fruit Music fora do VODKA. Se outro mod personaliza o mesmo arquivo do telefone, combine as alterações antes de substituir.
4. Extraia o ZIP do Fruit Music. Mescle `plugins`, `scripts` e `mods` com as pastas do VODKA. Use o arquivo `phone_kit_runtime.luau` fornecido para a tela de abertura e os efeitos. Deixe uma única cópia ativa.
5. Entre no modo história, abra o Fruit Music e adicione uma música reconhecida no rádio. Na playlist, escolha **Definir como playlist da estação**. Depois sintonize Fruit Music. Se uma faixa estiver pendente, confirme a identificação ou experimente uma faixa reconhecida ao vivo.

Com os controles da estação visíveis, use Home, End e Insert para voltar, avançar e alternar o modo aleatório. No controle, use LT, RT e clique no analógico direito (L2, R2 e R3). Para desinstalar, feche o jogo, remova os arquivos indicados em **Removal** e restaure o arquivo do Phone Kit que guardou.

## Source and dependencies

- [Phone Kit 0.3.0](https://github.com/dazacode/phone-kit/releases/tag/v0.3.0)
- [VISE](https://github.com/letilav0/VISE/releases)
- [WebView2](https://developer.microsoft.com/microsoft-edge/webview2/)

The source for the two plugins is in `docs/FruitMusic/source`. To recreate the repository, copy that folder's contents to an empty directory. Add the five files and the docs folder directly under `docs/FruitMusic` and this INSTALL.md at its root. Create `runtime` there and copy the extracted `scripts`, `mods` and `plugins` under it, omitting both compiled .asi files. See README.md for the build command.
