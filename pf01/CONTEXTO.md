# EXP21-PF01 · prefetch de descritores no A7xx Gen 1

## Mudança isolada

Base: EXP21 original recuperado em `76d3312a9b72f7b120a42d395a7fbdb2bd6570c1`. O controle reconstruído já bate byte a byte com o ELF EXP21 distribuído. A única mudança é o backport de [Mesa 9c707da5](https://gitlab.freedesktop.org/Danil/mesa/-/commit/9c707da58a2f7e796ccaae7db6346fd603ecbf5e), parte da [MR45752](https://gitlab.freedesktop.org/mesa/mesa/-/merge_requests/45752). O patch upstream cita falhas intermitentes na A725 com prefetch de descritores no preâmbulo do vertex shader. Não prova que é a causa do RE9.

O backport adapta apenas os pontos de inserção do membro e da flag à árvore antiga. O predicado do IR3 é o mesmo: **desabilitar somente a passagem de prefetch de descritores fora do fragment shader no A7xx Gen 1**. Não desabilita preâmbulos, leituras de descritores ou prefetch de fragment shader. Não inclui as outras duas correções da MR45752, IR3SYNC, SR01, mudança em Atomic64, fullsync ou mudanças de configuração do sistema.

## Validação

- Comparação de `src/` com o controle recuperado: só `freedreno_dev_info.h`, `freedreno_devices.py` e `ir3_nir.c` mudaram. Patch aplicado e reversão conferida.
- `check_prefetch.py` testa as condições reais extraídas das duas fontes com estados simulados: **72 casos**. Apenas os casos-alvo mudam; fragment shader, demais GPUs e flags de debug seguem iguais. A tabela gerada para FD725 contém o quirk e a de FD740 não.
- Build Android AArch64 com NDK r29, Meson 1.12.1 e Ninja 1.12.1. A variante tem as mesmas dependências, SONAME e exportação HAL do EXP21. Build ID `387d8dab9cb7154881169b7b748f703003b6b5f9`; ELF SHA-256 `fa7fc772b9752bef099a56016269e1fdfb417d03ac26c26f9e91246de612b53a`.
- ZIP AdrenoTools verificado: duas entradas, CRC íntegro, perfil **RE-Turnip A725 EXP21-PF01** (213), SHA-256 `99e06037e042fbad40bc8013f6442e7ba1f8bd61d4ca642536e2b43074cc3f50`. Não foi executado no POCO F5 nesta validação.

Para reconstruir: siga a receita do [EXP21 recuperado](../recovery/README.md), aplique `pf01/prefetch.patch` depois de `recovery/exp21.patch`, sem SR01 ou IR3SYNC, e compile o mesmo alvo Android. Para verificar o pacote distribuído, execute `python3 pf01/package.py --verify`.

## Teste físico

Importe o novo ZIP sem remover o original. No atalho do RE9, selecione **RE-Turnip A725 EXP21-PF01** e mantenha o WCP WRAP01, `local8`, `VKD3D_RE9_STRICT_MESHLET=1`, ambos os skips em 1 e `fullsync` desativado. Nenhuma mudança de zRAM, preempção, watchdog ou outros ajustes. Reinicie o contêiner, sem apagar caches. Use a mesma gravação de jogo e o mesmo trecho da escada. Se não chegar à cena ou voltar a congelar, basta relatar o ponto alcançado; para reverter, selecione EXP21 original e mantenha WRAP01. O nome genérico exposto pelo wrapper não distingue os dois ZIPs no log.

WRAP01, CULL02, EXP21, IR3SYNC e SR01 estão preservados.
