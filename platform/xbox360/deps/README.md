# deps/ — sysroot SDL2 / SDL-xenon (só o SDL2)

- Script: `build-sdl2.sh` (neste esqueleto). Ele faz só a parte do SDL2 do
  script do Diddy (`Diddy-Kong-Racing-Xbox-360/platform/xbox360/deps/build-all.sh`):
  sdl2-compat sobre SDL-xenon, com os mesmos comandos e o mesmo commit fixado
  (`d8198c2`, do `VERSIONS` do dkr360), gerando `libSDL2.a` + `libSDL3X.a` no
  sysroot. O `build.sh` daqui chama esse script quando
  `~/tgr360-work/sysroot` não tem `lib/libSDL2.a`. Aponte `DKR360=` para o
  clone do dkr360 se ele não estiver em `~/Diddy-Kong-Racing-Xbox-360` — o
  script precisa de lá só do patch `patches/sdl2-compat-xsdk.patch` e do
  cabeçalho `sdl2-headers/SDL_config_xsdk.h`.
- Por que não o `build-all.sh` do dkr360: ele precisa de
  `BS=<checkout do Golden Balloon/BattleShip>`, porque aplica o patch do
  ImGui em `$BS/libultraship/cmake/dependencies/patches/imgui-fixes-and-config.patch`.
  O brally não tem `libultraship/`, então o script falharia no passo do
  ImGui (depois do SDL2 já estar pronto, mas o `set -e` mata o build
  inteiro). Corrigido em 2026-12-03: o `build.sh` passou a chamar o
  `build-sdl2.sh` local.
- O CMake daqui só linka `libSDL2.a` + `libSDL3X.a` — igual ao CMake do
  dkr360, que linka os dois. Nenhuma outra biblioteca do `build-all.sh`
  (zlib, libzip, tinyxml2, json, spdlog, ogg, vorbis, opus, ImGui) é usada.
