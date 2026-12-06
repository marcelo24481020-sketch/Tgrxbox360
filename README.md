# Top Gear Rally para Xbox 360 — tgr360 (ESQUELETO v0)

> **Status: esqueleto, não é um port funcionando.**
> Não existe `.xex` aqui, nenhum build foi testado e o jogo **não abre**
> a partir destes arquivos. O que existe é a camada mínima de runtime
> copiada/adaptada do port do Diddy Kong Racing (dkr360), com o núcleo do
> jogo trocado pelo do Top Gear Rally (brally `ports/tgrally`), e a análise
> do que falta — ver [GAP_ANALYSIS.md](GAP_ANALYSIS.md).

Usuário: Marcelo — só tem um Xbox 360 RGH e um telefone, sem PC.
O trabalho de PC é feito aqui; ele só copia os arquivos prontos para o console.

## A ideia, em uma frase

Só usar o que faz o DKR360 rodar (boot, vídeo Xenos, áudio, entrada,
stubs, build) e **substituir só o núcleo do jogo**: sai o Golden Balloon /
Diddy Kong Racing, entra o `ports/tgrally` do brally. Nada de menu completo,
perfis, idiomas ou extras no esqueleto inicial.

## Correções ao plano original (`../TGR360_PLAN.md`)

1. **O TGR não lê a ROM em tempo de execução.** Diferente do Golden
   Balloon, que lê tudo da ROM, o port do brally extrai os dados do
   cartucho **no build** (`ports/tgrally/tools/assets.py`): só o que está
   depois de `ROM 0x70AB0` vira `romdata.bin`. Por isso este esqueleto usa
   `ROMDATA=file`: o `romdata.bin` vai ao lado do `.xex` e é lido na
   inicialização (`platform/os/romdata.c` já suporta isso). Não existe
   "copiar a ROM e pronto" — existe "extrair os dados da ROM e pronto".
2. **O jogo já pode ser uma biblioteca.** O `link.sh` do brally tem
   `HOST=lib`: compila o `main.c` com `-Dmain=tgr_main` e entrega
   `libtgrally.a`. O `tgr360_main.c` aqui é o `main()` do `.xex` e chama
   `tgr_main()` — o mesmo padrão do DKR (`mdkr64_headless_main`).
3. **A API de vídeo do TGR é limpa.** O `platform/render/rdr.h` é uma
   interface pequena e sem referência a API gráfica
   (`rdr_init`, `rdr_texture`, `rdr_triangles`, `rdr_rect`,
   `rdr_frame_begin/end`). O trabalho é implementar essa interface em
   Xenos — não é adaptar a `GfxRenderingAPI` fast3d do Golden Balloon.

## O que tem neste esqueleto

```
tgr360/
  README.md                  este arquivo
  GAP_ANALYSIS.md            o que é "só substituir" x o que precisa adaptar, arquivo por arquivo
  .gitignore                 nunca commitar .xex, ROM nem romdata.bin
  patches/
    base-commits.txt         commits do brally e do dkr360 inspecionados
    brally-xsdk.patch        1 hunk real (main -> tgr_main sob __XSDK__) + TODOs
  platform/xbox360/
    build.sh                 monta o .xex (precisa de xsdk + SDL-xenon; NÃO testado aqui)
    make-game-data.sh        valida a ROM USA, gera tgr.z64 + romdata.bin (testado
                             com a ROM do usuário: SHA1 confere, romdata.bin =
                             ROM[0x70AB0:], 7.927.120 bytes)
    cmake/tgr-xsdk.cmake     toolchain, adaptado do dkr-xsdk.cmake
    compat/include/          tgr_xsdk_prelude.h (define TGR_HOST_BIG_ENDIAN) e dlfcn.h mínimo
    project/CMakeLists.txt   build do jogo + camada 360 (NÃO testado: não há xsdk aqui)
    deps/README.md           sysroot SDL2/SDL-xenon: build-sdl2.sh local (só o SDL2; o script do dkr360 não serve)
    src/
      tgr360_main.c          main() do .xex: thread do jogo, chama tgr_main()
      gfx_xenos_tgr.cpp      rdr.h em Xenos (ESQUELETO: plumbing + TODO no combiner)
      host_xsdk.c            host.h em xsdk/SDL-xenon (arquivos/threads prontos;
                             áudio e controle ligados via SDL-xenon, NÃO testados)
      tgr360_menu.cpp        stub mínimo: sem menu no v0 (só no-ops para compilar)
      tgr360_prof.[ch]       perfilador por slots, adaptado do dkr360_prof
      xsdk_glue.c            LogMemory + span do heap, adaptado do dkr360
      xsdk_posix_stubs.c     lstat/utime
      xenos/rcp.vert/.frag   shaders do combiner RDR (v0: ciclo 1; ciclo 2/LOD = TODO)
      xenos/ui.vert/.frag    shaders do menu/overlay (mínimos)
```

## O que NÃO funciona ainda

- **Nenhum build foi feito.** Não há xsdk nesta máquina. O `CMakeLists.txt`
  e o `build.sh` são plausíveis, mas não compilados.
- **O combiner RDR não está mapeado.** `gfx_xenos_tgr.cpp` desenha com
  uma variante padrão e registra no log quando o combiner foge do mapeado.
  Sem isso, o jogo até abriria, mas com cores/texturas erradas.
- **Áudio e controle são stubs.** `host_xsdk.c` retorna "sem dispositivo"
  e "sem controle" até ligar o áudio SDL-xenon e o `host_pad_read`.
- **Sem menu.** Back não abre nada no v0; sair é desligando/fechando o jogo.
- **Sem teste no Xenia nem no console.**

## Como montar (quando houver xsdk + SDL-xenon)

Pré-requisitos, numa máquina Linux/WSL:

- xsdk + `xsdk-gcc` em `~/xsdk`, SDL-xenon compilado e `glslang-xenon`
  (os mesmos do port do Diddy Kong Racing)
- A sua própria ROM do Top Gear Rally (USA), `.z64` — **não distribua a ROM**

```sh
# 1. Dados do jogo (valida a ROM e extrai os dados; NÃO copia a ROM para o repo)
platform/xbox360/make-game-data.sh "Top Gear Rally (USA).z64" ~/tgr360-game
#    -> ~/tgr360-game/tgr.z64 e ~/tgr360-game/romdata.bin

# 2. Build (baixa o brally no commit fixado, aplica o patch, compila)
platform/xbox360/build.sh
#    -> ~/tgr360-work/build/tgr360.xex

# 3. No console RGH (Aurora): uma pasta com tgr360.xex + romdata.bin, e rodar o .xex
cp ~/tgr360-work/build/tgr360.xex ~/tgr360-game/
```

## Arquivos que NUNCA entram aqui

A ROM (`Top_Gear_Rally.zip`, `Top Gear Rally (USA).z64`, `tgr.z64`),
o `romdata.bin` extraído dela e qualquer `.xex`. O `.gitignore` bloqueia
todos. O `make-game-data.sh` escreve só na pasta de saída que você indicar.

## Origem / créditos

- Base do jogo: `jeff-strutb/brally` — decompilação byte-exact do
  Top Gear Rally, código próprio do projeto em CC0. Nada do jogo é
  distribuído aqui.
- Camada 360 modelo: `Matherzinho/Diddy-Kong-Racing-Xbox-360` — port por
  Matherzin, sobre o Golden Balloon. A estrutura de `platform/xbox360`,
  o `gfx_xenos.cpp`, o `build.sh` e os stubs foram o ponto de partida
  deste esqueleto.
