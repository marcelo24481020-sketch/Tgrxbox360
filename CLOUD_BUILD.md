# Montar o .xex na nuvem (GitHub Actions) — sem precisar de PC

Data: 2026-12-03. Usuário: Marcelo — só tem Xbox 360 RGH e telefone, sem PC.

## O problema

Para gerar o `tgr360.xex` falta montar a toolchain do xsdk (GCC 15 + binutils
+ newlib para `powerpc-xsdk-elf`). Isso precisa de vários GB de RAM. A
máquina onde está este esqueleto só tem ~600 MB livres — não dá. Não é falta
de arquivo: a ROM, o código do Diddy e o xsdk já estão aqui.

## A saída: montar na nuvem, de graça

O GitHub Actions empresta um computador Linux para rodar um build. O
`ubuntu-24.04` tem 4 vCPU e 16 GB de RAM num repositório público (2 vCPU e
8 GB num privado) — RAM de sobra para a toolchain. O disco é o ponto
apertado: 14 GB, e o guia do xsdk pede ~10 GB livres. O workflow abaixo
apaga a pasta de trabalho da toolchain depois de instalar e guarda só o
instalado em cache, para caber.

## O que já está pronto aqui

1. **Os dados do jogo** — `../game/` (fora deste esqueleto):
   - `tgr.z64` — a ROM do Marcelo normalizada, SHA-1
     `bfc51f086ebdb78904dc24ad0c3a2d946e26d022` (confere com o cartucho USA)
   - `romdata.bin` — 7.927.120 bytes (`ROM[0x70AB0:]`), o que o `.xex` lê
     na hora de abrir o jogo. Gerado em 2026-12-03 com o
     `make-game-data.sh`, sem erro.
   - Esses dois arquivos são do Marcelo e **nunca** vão para o GitHub.
2. **O workflow** — `.github/workflows/build-tgr360.yml` (neste esqueleto).
   Cada passo foi copiado de uma fonte verificada, nada foi inventado:
   pacotes e toolchain do `docs/GETTING_STARTED.md` do xsdk (§1, §3, §4,
   §5); SDL-xenon do README do port do Super Smash Bros. 64 do Matherzin
   (§2); o build do jogo é o próprio `platform/xbox360/build.sh`.
   O `.xex` **não** carrega os dados do jogo dentro dele: o CMake não
   referencia o `romdata.bin` em nada, ele só é lido na hora de rodar.
   Por isso o workflow passa na checagem do `build.sh` com um arquivo
   vazio — o `romdata.bin` de verdade entra só no console.
3. **Os commits fixados** — xsdk `9e6de98` (o mesmo checkout que este
   esqueleto usou), SDL-xenon `adb87a74`, Diddy `e4e78636`, brally
   `5cb549df` (esse último o `build.sh` já fixa sozinho).

## O que falta o Marcelo decidir/fazer

1. Criar uma conta no GitHub (dá para criar pelo navegador do telefone)
   e um repositório com este esqueleto na raiz (README, GAP_ANALYSIS,
   `patches/`, `platform/` e `.github/`). Repositório **público** é melhor
   aqui: o computador emprestado é maior (4 vCPU / 16 GB) e os minutos são
   gratuitos. O esqueleto não tem jogo nenhum dentro — só código e
   scripts — então não há nada de errado em deixar público. Privado
   também funciona, com 2 vCPU / 8 GB e 2.000 minutos grátis por mês.
2. Em Actions, rodar o workflow `build-tgr360` (botão "Run workflow").
   A primeira vez demora (a toolchain leva dezenas de minutos) e o
   resultado aparece em "Artifacts": o `tgr360.xex`.
3. Baixar o `.xex` no telefone e passar para o Xbox junto com o
   `romdata.bin` que já está pronto aqui. No console, os dois ficam na
   mesma pasta e abre-se o `.xex` pelo Aurora.

## O que ainda pode dar errado (honesto)

- **O workflow nunca rodou.** A primeira execução vai encontrar o primeiro
  erro de verdade — os suspeitos já conhecidos são o `arena.s` gerado
  (ver se monta com o assembler do xsdk) e os TODOs do combiner no
  `gfx_xenos_tgr.cpp`. O log do workflow diz qual é, e a correção entra no
  esqueleto. (O script de dependências do Diddy **não** é mais um suspeito:
  em 2026-12-03 ele foi trocado pelo `platform/xbox360/deps/build-sdl2.sh`
  local, porque o script do Diddy falha sem o `libultraship/` do Golden
  Balloon — e o CMake daqui só linka `libSDL2.a` + `libSDL3X.a`, que o
  `build-sdl2.sh` gera; o `libSDL3X.a` faltava no link e foi acrescentado.)
- **Disco.** Se faltar espaço nos 14 GB, a saída é um runner maior (pago)
  ou um PC emprestado. O workflow imprime o espaço livre antes de cada
  etapa, então dá para ver onde acabou.
- **Depois do build, ainda falta testar** no Xenia e no console RGH, e o
  combiner/áudio/controle ainda são o esqueleto v0 — o `.xex` é o próximo
  passo, não o jogo pronto.

## Resumo para o console (quando o .xex existir)

Pasta no Xbox RGH (Aurora), tudo junto:

- `tgr360.xex` — vem do Actions
- `romdata.bin` — já pronto aqui, 7.927.120 bytes
