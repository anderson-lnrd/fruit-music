# Fruit Music — créditos e licenças

A leitura de rótulos da versão 0.7.1 usa como referência a estrutura
descrita em `src/song_hook.cpp` de
[GTA-6-Custom-Radio-Station](https://github.com/kunaiss/GTA-6-Custom-Radio-Station)
(GPL-3.0). O mod consulta a tabela sem instalar o hook dessa referência.

Desde a versão 0.5, o planejador também compila o leitor de controles
PlayStation USB/Bluetooth de `src/ds_pad.cpp` do fork VODKA indicado abaixo (GPL-3.0).

A versão 0.4 usa a leitura de componentes de HUD adaptada de
`src/wheel_probe.cpp` e o codificador BC7 de `src/custom_logo.cpp` do
[fork VODKA](https://github.com/JaredWogan/GTA-6-Custom-Radio-Station-VODKA)
sob GPL-3.0. O codificador só é vinculado ao utilitário offline fruit_art.
O formato DGTX v2 segue a especificação do [VISE](https://github.com/letilav0/VISE)
em `scripts/stream-texture/dgtex.py`.

O piloto em `pilot.hpp` e `pilot_game.hpp` usa o formato de programa de
`src/real_station.cpp` e a organização da roda de `src/wheel_inject.cpp` do
mesmo projeto. A pesquisa das funções de criação também usou
`mods/custom-radio/src/native_stations.rs` de
[BBC Mods](https://github.com/PrintTheUniverse/bbc-mods-additions) (GPL-3.0).
O piloto usa o ID de uma faixa do catálogo local e a rotina de adição de
programas identificada no executável 1.0.2.1. Não inclui decodificador externo.


O arquivo radio_tracks.json é do projeto GTA-VI-Rich-Presence, de michaelpopi1
e colaboradores: https://github.com/michaelpopi1/GTA-VI-Rich-Presence.
Distribuído sob GNU GPL versão 3; veja GPL-3.0.txt. Contém metadados e
identificadores, não contém áudio. A consulta de rádio é uma implementação
independente baseada nas assinaturas indicadas pelo projeto e pelo SDK VISE.

Os nomes e identificadores de emissoras em fruit_music_radio.luau usam a
tabela RADIO_STATION_BY_HASH de scripts/discord_rpc.luau do mesmo projeto
GTA-VI-Rich-Presence (GPL-3.0).

## Distribuição

O código de Fruit Music é distribuído sob GNU GPL versão 3. Os arquivos de terceiros mantêm seus avisos e suas licenças.

- Phone Kit 0.3.0 de dazacode, https://github.com/dazacode/phone-kit. O arquivo scripts/phone_kit_runtime.luau foi modificado para a abertura do aplicativo e os efeitos de navegação. Opção MIT. Consulte PHONE-KIT-LICENSE-MIT.txt e PHONE-KIT-NOTICE.md.
- VISE SDK, cabeçalho vise.h de letilav0. A licença MIT está em third_party/vise/LICENSE.
- O leitor de controle em third_party/controller é distribuído sob GPL-3.0. As adaptações da estação e do HUD são específicas para Fruit Music.
- Os créditos do catálogo também acompanham o aplicativo. O pacote usa identificadores de faixas e uma textura própria da estação. O áudio vem da instalação do jogador.

O pacote inclui o plugin, o host e o SDK originais do Phone Kit 0.3.0 sob a licença MIT, com o runtime adaptado de Fruit Music. Os seis arquivos originais são conferidos com o manifesto phone-kit-0.3.0.json durante o empacotamento.
