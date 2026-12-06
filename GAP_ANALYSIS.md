# GAP_ANALYSIS.md — o que é "só substituir" e o que precisa adaptar

Data: 2026-12-03. Base inspecionada: `dkr360` no commit
`e4e78636` e `brally` no commit `5cb549df` (ver `patches/base-commits.txt`).

Direção do usuário: **usar só o que faz o DKR360 rodar e substituir só
o necessário para rodar o Top Gear Rally**. Nada de reescrita completa,
nada de extras (menu completo, perfis, idiomas) no esqueleto inicial.

## 0. Resumo em uma tabela

| Peça | Origem no DKR360 | No TGR360 | Esforço |
|---|---|---|---|
| Boot / `main()` do `.xex` | `dkr360_main.c` (176 linhas) | `tgr360_main.c` — mesma forma, chama `tgr_main()` | **Só substituir** |
| Dados do jogo | `make-game-data.sh` → `dkr.z64` | `make-game-data.sh` → `tgr.z64` + `romdata.bin` | **Substituir + 1 passo a mais** (§1.2) |
| Núcleo do jogo | Golden Balloon (DKR) | `brally/ports/tgrally` | **Só substituir** (troca de fonte) |
| Host (SO) | `platform_sdl_min.c` + SDL2 | `host_xsdk.c` implementando `host.h` | **Adaptar** (interface já existe) |
| Renderizador | `gfx_xenos.cpp` (GfxRenderingAPI fast3d) | `gfx_xenos_tgr.cpp` (interface `rdr.h`) | **Adaptar** — o maior trabalho (§3) |
| Áudio | áudio do Golden Balloon | mixer do TGR + `host_audio_open` | **Adaptar** (§5) |
| Entrada | SDL + fallback XAM | `host_pad_read` → `si.c` | **Só ligar** (§6) |
| Stubs POSIX / glue / perfil | `dkr360_stubs.c`, `xsdk_glue.c`, `dkr360_prof.*` | mesmos, renomeados | **Só substituir** |
| Menu do console | `dkr360_menu.cpp` (1.211 linhas, ImGui) | **fora do v0** — stub no-op | Não fazer agora |
| Build | `build.sh` + CMake do DKR | `build.sh` + CMake, apontando para o brally | **Adaptar** (§7) |

## 1. Só substituir

### 1.1 O núcleo do jogo

O DKR360 é: **Golden Balloon + patch + camada 360**. O TGR360 é:
**brally `ports/tgrally` + patch + camada 360**. O núcleo é uma troca de
fonte, não uma reescrita:

- `brally/ports/tgrally/src/*.c` — o jogo decompilado (572 funções,
  byte-exact). O `build.sh` do brally (`ports/tgrally/build.sh`) já
  compila cada TU; o CMake daqui só lista os mesmos arquivos.
- `brally/ports/tgrally/platform/os/*.c` (exceto `main.c`, ver §1.4),
  `platform/audio/*.c`, `platform/gfx/gfx.c` + `rcp.c`,
  `platform/libc/*.c` — entram no build como estão, igual o `link.sh`
  do brally já lista (`SRCS=...`).
- O decomp (`src/tgrally/`) **não muda para um port** — regra do próprio
  brally. Só a camada de plataforma recebe patch.

### 1.2 Os dados do jogo — substituir, com um passo a mais

No DKR, o Golden Balloon **lê tudo da ROM em tempo de execução**, então
o `make-game-data.sh` só valida e normaliza a ROM para `dkr.z64`.

No TGR é diferente — e isso é uma correção ao plano original: o port do
brally **extrai os dados no build** (`ports/tgrally/tools/assets.py`).
Do cartucho, só importa o que está depois de `ROM 0x70AB0` (o `.data` /
`.rodata` inicializado e tudo o que o jogo carrega via PI: pistas,
modelos, texturas, sons). Cabeçalho, boot e código compilado
(`0x0..0x70AB0`) ficam de fora; **nada lê a ROM em tempo de execução**.

Por isso o `make-game-data.sh` daqui faz duas coisas, e as duas já foram
testadas com a ROM do usuário (ver README):

1. valida a ROM USA (cabeçalho `TOP GEAR RALLY`, código `NGRE`, SHA1
   `bfc51f086ebdb78904dc24ad0c3a2d946e26d022`, 8 MB) e normaliza a ordem
   de bytes para `tgr.z64`;
2. extrai `romdata.bin` = `ROM[0x70AB0:]` (7.927.120 bytes — verificado
   com a ROM do usuário).

E o build usa `ROMDATA=file`: o `romdata.bin` vai ao lado do `.xex` e é
lido na inicialização por `platform/os/romdata.c` — **código que já
existe no brally, sem patch**. A ROM em si nunca entra no repo nem no
`.xex`. O `tgr.z64` fica guardado ao lado como cópia do usuário.

### 1.3 Stubs, glue e perfilador — copiar e renomear

- `xsdk_posix_stubs.c` (lstat/utime) e o prelúdio
  (`tgr_xsdk_prelude.h`, adaptado do `dkr_xsdk_prelude.h`): iguais,
  só trocando o prefixo `DKR`/`MDKR` por `TGR`.
- `xsdk_glue.c`: `Tgr360_LogMemory` + span do heap (o `gfx_xenos_tgr.cpp`
  usa para os checks de ponteiro). Mesma forma do DKR.
- `tgr360_prof.[ch]`: mesmo medidor por slots (tempo via `mftb` do
  PowerPC), com os slots renomeados — `RCP` no lugar de `WALK`,
  sem `REPLAY` (o TGR não tem interpolação de quadros como o Golden
  Balloon) e sem `COPY` (sem cópia de arena por replay).

### 1.4 O `main()` — substituir por uma linha

O `link.sh` do brally já prevê `HOST=lib`: compila `main.c` com
`-Dmain=tgr_main` e entrega `libtgrally.a`. O patch deste esqueleto faz
o mesmo sob `__XSDK__` (hunk 1, verificado). O `tgr360_main.c` é o
`main()` do `.xex` e só faz o que o `dkr360_main.c` faz:

- log, cria as pastas `tgr360/` e `tgr360/saves`;
- abre a thread do jogo com pilha de 16 MB no hardware thread 2
  (a thread principal do xsdk tem 1 MB — estourar a pilha trava o
  console sem deixar log, como o DKR já descobriu);
- chama `tgr_main(argc, argv)` e espera ela voltar.

Nada de idiomas, scripts de entrada ou autopilot no v0 — isso era
específico do DKR.

## 2. Precisa adaptar (mas a interface já existe)

### 2.1 O host — `host_xsdk.c`

O TGR não usa SDL direto: ele fala com o SO por uma interface pequena e
documentada, `ports/brally/platform/host/host.h` (~180 linhas). O
`host/posix` (327 linhas) e o `host/null` (127 linhas) são a referência;
o `host_xsdk.c` aqui implementa a mesma interface:

| Função `host.h` | No `host_xsdk.c` (v0) | Origem |
|---|---|---|
| `host_ticks_ns`, `host_sleep_ms` | `clock_gettime(CLOCK_MONOTONIC)` / `nanosleep` | POSIX, igual ao `host_posix` |
| mutex/cond/thread | `pthread_*` (mutex recursivo) | igual ao `host_posix` |
| `host_mkdir`, dirs | `game:\` = pasta do `.xex`, saves em `game:\tgr360` | DKR (`dkr360\`) |
| `host_window_open` etc. | abre o display Xenos (720p) via `tgr360_video_init` | DKR (`dkr360_video_init`) |
| `host_present` | não usado: `rdr_presents() = 1`, o renderer apresenta | `rdr.h` |
| `host_audio_open/close` | **TODO P0** — ligar no áudio SDL-xenon (§5) | DKR (SDL2) |
| `host_pad_read` | **TODO P0** — SDL-xenon + fallback XAM (§6) | DKR (`platform_sdl_min.c`) |
| `host_music_dir`, `host_stream_*` | retornam NULL — o TGR não tem música de CD | — |
| `host_udp_*`, `host_spawn_self/kill` | stubs de falha — o núcleo do TGR não usa rede nem respawn | — |

O `host/null` é o modelo do mínimo: o jogo roda sem janela, sem entrada
e sem áudio. O `host_xsdk.c` começa dele e vai ligando cada peça.

### 2.2 O build — `build.sh` + CMake

O build do TGR no PC não é CMake: é `ports/tgrally/build.sh` (compila
o núcleo TU a TU via `cc.sh`) + `link.sh` (junta plataforma + host +
renderer). O CMake daqui converte o `link.sh` para o xsdk:

- fontes do núcleo: `ports/tgrally/src/*.c` (glob, igual o `build.sh`);
- fontes da plataforma: a lista exata do `link.sh` (`os/*.c`,
  `audio/*.c`, `gfx/*.c`, `libc/*.c`) + `host_xsdk.c` +
  `gfx_xenos_tgr.cpp`;
- flags do núcleo: `-ffp-contract=off -fno-strict-aliasing -fwrapv
  -fno-common`, iguais às do `build.sh` (o `-ffp-contract=off` mantém a
  física/trigonométrica bit-exact, como no DKR);
- `romdata.bin` **não** é embutido: o `.S` com `.incbin` do `assets.py`
  é para o assembler do PC — no xsdk usa-se `ROMDATA=file`.

**Gap do build (verificado na auditoria de 2026-12-06):** o `build.sh`
do brally gera arquivos com `tools/globals.py` (`gen/tgr_syms.c`,
`gen/arena.s`, `gen/tgr_region.h`). Dois erros foram achados e corrigidos
nessa auditoria: (1) o `globals.py` escreve em `OUT/gen/` e o `build.sh`
procurava em `OUT/` — um nível errado, o build morreria ali mesmo com o
libclang instalado; (2) o CMake não incluía o `arena.s` no build — sem
ele os `D_80XXXXXX` não têm definição e o link falha. O `arena.s` gerado
foi testado: monta (GAS, `.type`/`.size`/`.space`/aliases) e o
`tgr_syms.c` gerado compila; o `globals.py` roda e produz 847 símbolos
na arena, 68 nativos, 544 levantados em 4845 runs.

## 3. O maior trabalho: o renderizador

### 3.1 As duas APIs, lado a lado

**DKR / Golden Balloon — `GfxRenderingAPI`** (o que o `gfx_xenos.cpp`
de 1.362 linhas implementa): o frontend fast3d já fez o trabalho de
CPU — clipping no near plane, transformação de vértices — e entrega
triângulos prontos com `upload_texture`, `set_viewport`, `set_scissor`,
`set_blend_mode`, `draw_triangles`. O combiner vive em constantes do
shader, com **256 variantes** de `fast3d.frag` (uma por combinação de
bits: textura 0/1, 2 ciclos, kill, noise...).

**TGR — `platform/render/rdr.h`** (114 linhas, sem referência a API
gráfica): o `platform/gfx/rcp.c` (1.324 linhas, o interpretador RCP
completo — **não** é placeholder; o placeholder é só o `gfx.c`, que faz
o digest das display lists para lockstep) já faz o trabalho de RSP/RDP
em software e entrega ao renderer só o trabalho do RDP:

- `rdr_triangles(st, v, n)`: triângulos em clip space (`x/w, y/w` em
  `-1..1`), com cor de shade e coordenadas de textura, sob um
  `RdrState` (combiner de 2 ciclos, 2 tiles decodificados, blender,
  fog, scissor em pixels do framebuffer);
- `rdr_rect(...)`: retângulos de fill/textura/cópia — **não existe
  equivalente no fast3d**, tem que virar dois triângulos ou um caminho
  próprio no Xenos;
- `rdr_texture(rgba, w, h)`: a textura já chega decodificada em RGBA8
  (o `rcp.c` decodifica o tile da TMEM) — o renderer não precisa
  entender formatos de textura do N64;
- `rdr_frame_begin(fb_w, fb_h)` / `rdr_frame_end()` / `rdr_vi(ctrl)`.

### 3.2 Por que não dá para reutilizar o `gfx_xenos.cpp` como está

1. Ele fala `GfxRenderingAPI`, e o TGR fala `rdr.h`. Não há função
   `draw_triangles` no TGR — há `rdr_triangles` com outro estado.
2. O combiner é outro: o RDR tem `RDR_CC_*` (até `LOD_FRAC`,
   `PRIM_LOD_FRAC`, `K4/K5`), 2 ciclos com `RdrCombine.rgb[2][4]` /
   `a[2][4]`, `fog_blend`, `alpha_compare`, `cvg_*`, LOD com até 8
   níveis. As 256 variantes do `fast3d.frag` não cobrem isso — o
   shader precisa ser outro, no desenho do `rdr_gl.c` / `rdr_vulkan.c`
   do brally (bloco uniforme `U` de 816 bytes: `cc[4][4]`, `prim`,
   `env`, `fog`, `tile[10]`).
3. Coordenadas são outras: o TGR entrega clip space e pixels do
   framebuffer N64 (`fb_w x fb_h`, em geral 320x240); o DKR recebia
   viewports/scissors do canto inferior esquerdo, já virados. A
   conversão para 1280x720 com letterbox 4:3 é do `rdr_xenos`.
4. O `rdr_gl.c` (792 linhas) e o `rdr_vulkan.c` (1.559 linhas) são a
   referência correta para o `rdr_xenos` — não o `gfx_xenos.cpp`.
   O que **se aproveita** do `gfx_xenos.cpp`: o plumbing Xenos —
   abrir a GPU, `present` 720p com 3 front buffers, pools de memória
   GPU, anel de vértices, upload de textura, `ui_draw` para overlay.
   O `gfx_xenos_tgr.cpp` deste esqueleto é isso: plumbing + `rdr_*`
   com o mapeamento do combiner marcado como TODO.

### 3.3 O que o esqueleto faz hoje no vídeo

- `rdr_init` / `rdr_window`: abre GPU + display (ou headless no Xenia).
- `rdr_texture`: upload RGBA8 para o pool de texturas Xenos (descritor
  preenchido por `xsdk_texture_init` + `xsdk_texture_attach`, como o DKR).
- `rdr_triangles` / `rdr_rect`: convertem vértices e chamam o desenho
  com a **variante padrão** do shader; quando o combiner foge do
  mapeado, registra `tgr360: combiner não mapeado` no log e desenha
  mesmo assim (cores erradas, mas sem crash — para o bring-up).
- `rdr_frame_begin` abre o alvo eDRAM (`xsdk_gpu_set_target`);
  `rdr_frame_end` resolve para o front buffer e apresenta, e espera a
  GPU antes do próximo quadro reutilizar o anel de vértices.
- `rdr_covers() = 0`: o `rcp.c` faz o próprio fill de cobertura.
- `rdr_frame_pixels() = NULL`: `rdr_presents() = 1`, o renderer
  apresenta sozinho (screenshots por readback ficam para depois).

## 4. Riscos

### 4.1 Big-endian — o risco mais traiçoeiro

O Xenon é big-endian, como o N64. Isso **ajuda e atrapalha ao mesmo
tempo**:

- Ajuda: os dados do jogo na arena já são big-endian (`rcp.c`: "display
  lists and everything they point at are big-endian in game memory").
- Atrapalha: o port do brally foi escrito para host little-endian, e
  vários lugares fazem swap **explícito** assumindo host LE. No Xenon,
  esse swap vira double-swap. Auditoria obrigatória, arquivo por arquivo:
  - `platform/gfx/rcp.c`: TMEM (palavras trocadas nas linhas ímpares),
    leituras `rd32()` e decodificação de tiles;
  - `platform/gfx/gfx.c`: `rd32()` do digest;
  - `platform/audio/mixer.c`: o anel de saída é 16-bit estéreo
    big-endian, e o mixer soma nele como o original fazia;
  - `platform/os/*`: `tgr_wr32`, `lift.c` e o `TGR_PTR` — a arena é
    um buffer próprio (`tgr_rdram`, 8 MB), então a aritmética de
    ponteiros é segura **enquanto** ninguém assumir que um endereço
    original `0x80000000+` é um ponteiro nativo.
- O prelúdio deste esqueleto define `TGR_HOST_BIG_ENDIAN` quando o
  alvo é BE; o patch futuro usa esse gate, no mesmo padrão do
  `MDKR_HOST_BIG_ENDIAN` do DKR. **Nada de trocar swaps às cegas.**

### 4.2 Mapa de endereços

No DKR, a imagem ficava em `0x82000000` e o heap começava perto de 0 —
o `dkr_resolve` existia porque o caminho ILP32 do Golden Balloon supunha
globais abaixo de 16 MB. No TGR, o jogo usa endereços originais
`0x80000000+` **dentro da arena** (`TGR_PTR` traduz para
`tgr_rdram + (a & 0x7FFFFF)`), então o jogo em si não colide com a
imagem. O que precisa de atenção é o `tgr_fnaddr()` / ponteiros nativos
guardados no lugar de endereços originais (`tgr_dump_state` mostra o
mecanismo) e qualquer `malloc` grande da arena — verificar contra o
`xsdk_glue.c` (span do heap) no primeiro build.

### 4.3 Áudio

- O mixer do TGR (`platform/audio/mixer.c`, 254 linhas) é o mixer do
  MIPS reescrito em C, instrução por instrução, com o anel de saída
  big-endian. Ele **não** precisa de adaptação — precisa de um
  `host_audio_open` que o drene.
- O `platform/audio/out.c` (189 linhas) já faz o resto: anel float,
  resampling por sinc de 32 taps (o som do N64 a 22 kHz para 48 kHz sem
  o sinc fica chiado, −12 dB a 3 kHz), e compensação de drift de até
  0,2%. O host só precisa chamar o callback com o ritmo certo.
- No DKR, o áudio foi para a hardware thread 4 e o jogo para a 2.
  O mesmo desenho serve aqui; o `host_xsdk.c` marca isso como TODO P0.

### 4.4 Entrada

- O caminho já existe e é curto: `host_pad_read(&hp)` →
  `platform/os/si.c::tgr_input_frame()` → botões do N64 (A, B, Z,
  Start, L, R, C, d-pad) e stick com dead zone. O `host_pad` tem o
  layout DirectInput/XInput (botões 0..15, sticks −1..1).
- Falta só ligar: SDL-xenon + fallback XAM, igual ao DKR. O jogo lê
  1 ou 2 controles (`tgr_pads()`); o `keys.cfg` (teclas e botões
  configuráveis) vive na pasta de saves.
- No v0, `host_pad_read` retorna 0 (sem controle): o jogo abre, mas
  não dá para jogar — por isso é P0, não "extra".

### 4.5 Performance — sem promessa de 60 fps

- O Golden Balloon interpola quadros para 60 fps; o TGR **não tem**
  interpolação. A meta é o framerate original, medido depois — sem
  prometer 60.
- O DKR precisou de cache de texturas, agrupamento de triângulos e 3
  front buffers para não cair a 20 fps no console. O `rcp.c` já tem
  um cache de texturas (`s_cache`, `rdr_texture`/`rdr_texture_free`);
  o `tgr360_prof.c` mede `RCP`/`ENDFRAME`/`TEXTURE`/`GPUWAIT` para
  achar o gargalo no primeiro teste real.
- O renderizador do TGR desenha em 320x240 (framebuffer N64) e escala
  para 720p — menos pixels que o DKR, o que ajuda.

## 5. Arquivo por arquivo — de onde veio cada arquivo do esqueleto

### Do `dkr360/platform/xbox360/` (modelo)

| Arquivo original | No esqueleto | Status |
|---|---|---|
| `build.sh` (32 linhas) | `platform/xbox360/build.sh` | adaptado: brally no lugar do Golden Balloon, `romdata.bin` no lugar de `dkr.z64` em runtime |
| `make-game-data.sh` | `platform/xbox360/make-game-data.sh` | adaptado: valida NGRE/SHA1 USA, gera `tgr.z64` + `romdata.bin` |
| `cmake/dkr-xsdk.cmake` | `cmake/tgr-xsdk.cmake` | adaptado: prefixos `DKR`→`TGR`, sysroot `~/tgr360-work/sysroot` |
| `compat/include/dkr_xsdk_prelude.h` | `compat/include/tgr_xsdk_prelude.h` | adaptado: `TGR_HOST_BIG_ENDIAN` |
| `compat/include/dlfcn.h` | `compat/include/dlfcn.h` | stub mínimo equivalente |
| `project/CMakeLists.txt` (158 linhas) | `project/CMakeLists.txt` | **reescrito**: fontes do brally + `HOST=lib`, sem variantes fast3d |
| `src/dkr360_main.c` (176 linhas) | `src/tgr360_main.c` | adaptado: chama `tgr_main()`, sem idiomas/scripts |
| `src/gfx_xenos.cpp` (1.362 linhas) | `src/gfx_xenos_tgr.cpp` | **reescrito como esqueleto**: plumbing Xenos + `rdr.h`, combiner TODO |
| `src/dkr360_menu.cpp` (1.211 linhas) | `src/tgr360_menu.cpp` | **fora do v0**: stub no-op |
| `src/dkr360_prof.[ch]` | `src/tgr360_prof.[ch]` | adaptado: slots do TGR |
| `src/xsdk_glue.c` (259 linhas) | `src/xsdk_glue.c` | adaptado, enxugado |
| `src/xsdk_posix_stubs.c` | `src/xsdk_posix_stubs.c` | adaptado |
| `src/dkr360_stubs.c` | — | **não incluído**: stubs de HarfBuzz/mod do Golden Balloon, sem equivalente no TGR |
| `src/xenos/fast3d.*`, `ui.*` | `src/xenos/rcp.*`, `ui.*` | `ui.*` mínimos novos; `rcp.*` substitui o `fast3d.*` |
| `deps/build-all.sh` | `deps/build-sdl2.sh` | **só o SDL2**: o script do dkr360 precisa do `libultraship/` do Golden Balloon (patch do ImGui) e o brally não tem — ver `deps/README.md` |

### Do `brally` (núcleo — entra no build, não é copiado para cá)

| Arquivo | Papel no build 360 |
|---|---|
| `ports/tgrally/src/*.c` | o jogo; compilado pelo CMake (glob) |
| `ports/tgrally/platform/os/main.c` | vira `tgr_main()` via patch (hunk 1) |
| `ports/tgrally/platform/os/addr.c, romdata.c, lift.c, thread.c, checkrun.c, io.c, si.c, trace.c, sha1.c` | camada de SO, como no `link.sh` |
| `ports/tgrally/platform/audio/mixer.c, out.c` | mixer + saída de áudio |
| `ports/tgrally/platform/gfx/gfx.c, rcp.c` | digest + interpretador RCP |
| `ports/tgrally/platform/libc/xprintf.c, bstring.c` | libc mínima do port |
| `ports/tgrally/platform/render/rdr.h` | a interface que o `gfx_xenos_tgr.cpp` implementa |
| `ports/tgrally/tools/assets.py` | extração do `romdata.bin` (usado pelo `make-game-data.sh`) |
| `ports/tgrally/tools/globals.py` | gera `gen/` (símbolos/arena) — ver §2.2 |

## 6. Próximo passo concreto

1. Numa máquina com xsdk + SDL-xenon: rodar `make-game-data.sh`
   (já testado) e depois `build.sh` até o primeiro erro de compilação
   — o primeiro erro vai ser no `arena.s` gerado ou no host, não no
   jogo.
2. Ligar áudio e controle no `host_xsdk.c` (os dois TODOs P0).
3. Mapear o combiner RDR no `gfx_xenos_tgr.cpp` + `rcp.frag`
   (começar pelos combiners mais comuns e registrar os demais no log).
4. Primeiro teste no Xenia Canary (sem display, igual ao DKR):
   boot → menu → corrida, com o log `tgr360.log` na mão. Só depois,
   teste no console RGH.
