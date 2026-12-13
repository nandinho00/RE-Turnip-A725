# EXP21 — isolamento da MR45752

O objetivo da primeira rodada é entrar no gameplay. Deixe os dois skips
ativos nas três variantes. Registre separadamente a qualidade do menu,
personagens, geometria e travamentos. Não use a ausência de cenário
com os dois dispatches omitidos como medida de correção do culling.

| Variante | Única mudança funcional em relação à EXP21 | Commit de origem |
|---|---|---|
| MR-A | Restringe prefetch de descritores a fragment shaders no a7xx gen1 | 70fcc26da84c2ea077ff38b51e0386f9dda0e80f |
| MR-B | Desativa early preamble ao detectar desvios condicionais no preâmbulo | 77145eca5a2aab82f8ccbca6fb1424cc3f52022b |
| MR-C | Evita o reúso de GPRs nos grupos alias.tex | 2f587e87db9c6b265e5ee7dec052e888ec7f6ce6 |

## Teste único por variante

Importe cada ZIP sem extrair no Ludashi. Use o mesmo contêiner e o mesmo
VKD3D NX02v1. Feche completamente o jogo e o contêiner antes de selecionar
a próxima variante. Mantenha o restante da configuração do controle.
Não defina IR3_SHADER_DEBUG, FD_DEV_FEATURES, VKD3D_RE9_FRESH_SHADER,
VKD3D_SHADER_DUMP_PATH nem outras opções de dump. Não é preciso apagar caches.
A primeira compilação normal do driver pode levar mais tempo.

```ini
VKD3D_RE9_NX02=1
VKD3D_RE9_A725_BYPASS=1
VKD3D_RE9_SKIP_SUSPECT=1
VKD3D_RE9_SKIP_SUSPECT2=1
VKD3D_RE9_SUBGROUP_MIN=1
VKD3D_SHADER_MODEL=6_6
VKD3D_DEBUG=err
VKD3D_LOG_FILE=./nx02-isolated.log
```

No CMD do Windows, antes de abrir o jogo, use o comando abaixo com
a letra da variante atual. Interrompa com Ctrl+C após o teste.

```bat
adb logcat -T 1 -v threadtime RE9EXP20:I *:S > MR-A-adb.txt
```

Procure a linha EXP21 MR-A, MR-B ou MR-C com o nome da quirk,
valor 1 e cache de 32 dígitos hexadecimais. O marcador genérico
EXP21 GAMEPLAY ACTIVE é compartilhado. O UUID deve mudar entre variantes
no mesmo aparelho. O log ADB é separado do arquivo de VKD3D.
Antes do próximo teste guarde o log do Wine, o ADB e o nx02-isolated.log
em pasta própria. Renomeie o arquivo VKD3D após fechar o jogo.
A falta de marcador requer conferir o driver selecionado antes de atribuir
um resultado. Não execute o culling nesta rodada.

## Reprodução e verificação

Cada patch parte da [EXP21 original](../../../recovery/README.md),
Mesa 1c87c60187064c60a10378fa79e20debf0941f97, árvore
d47a210f5f45233339eed1ca0f6d94a58665421b. Aplique apenas um patch por
árvore. Com o ambiente original ativado, índice Git da EXP21 preparado e
packagecache restaurado, execute por exemplo
`bash build.sh A /caminho/mesa /caminho/android-ndk-r29`.
O script de reprodução usa diretório de build novo e confere a árvore
esperada antes de configurar o Meson. Os ZIPs publicados usaram Ninja
incremental com retorno à base entre variantes, conferindo os arquivos
contra índices independentes. NDK r29, Clang 21, Meson 1.12.1, Ninja
1.12.1, Android ARM64 API 35, SDK 36, release KGSL. O diretório de
trabalho foi isolado do original. O prefixo de instalação permaneceu igual, sem executar install.

Os relatórios MR-*.txt incluem hashes das árvores Mesa, Build IDs e
verificação das duas entradas FD725. O Build ID do ELF entra em
tu_device_get_cache_uuid e separa pipelineCacheUUID e o cache de disco
do Turnip. O UUID observado no aparelho também incorpora o chip e as
opções de compilação. Isso não desativa caches próprios do jogo ou do
VKD3D. Os marcadores apenas leem a quirk efetiva e o UUID na criação do
dispositivo. Não houve modificação em NX02v1. Validação física pendente.

## Entregas verificadas

* NX02-MR-A — 2e80aba776721ec70ff5593e33aa2564200a30be — [ZIP](https://raw.githubusercontent.com/nandinho00/RE-Turnip-A725/2e80aba776721ec70ff5593e33aa2564200a30be/handoff/MR45752/isolated/EXP21-MR-A.zip) · [patch](https://raw.githubusercontent.com/nandinho00/RE-Turnip-A725/2e80aba776721ec70ff5593e33aa2564200a30be/handoff/MR45752/isolated/MR-A.patch) · [verificação](MR-A.txt)
* NX02-MR-B — 48716bb744fc94f8aca707aafe1f6d3f1b86a1dd — [ZIP](https://raw.githubusercontent.com/nandinho00/RE-Turnip-A725/48716bb744fc94f8aca707aafe1f6d3f1b86a1dd/handoff/MR45752/isolated/EXP21-MR-B.zip) · [patch](https://raw.githubusercontent.com/nandinho00/RE-Turnip-A725/48716bb744fc94f8aca707aafe1f6d3f1b86a1dd/handoff/MR45752/isolated/MR-B.patch) · [verificação](MR-B.txt)
* NX02-MR-C — 2db72a723a85b6d195f2f6bf47136fe555c2e63d — [ZIP](https://raw.githubusercontent.com/nandinho00/RE-Turnip-A725/2db72a723a85b6d195f2f6bf47136fe555c2e63d/handoff/MR45752/isolated/EXP21-MR-C.zip) · [patch](https://raw.githubusercontent.com/nandinho00/RE-Turnip-A725/2db72a723a85b6d195f2f6bf47136fe555c2e63d/handoff/MR45752/isolated/MR-C.patch) · [verificação](MR-C.txt)

[SHA-256 dos arquivos](SHA256SUMS). Os três ELFs finais são idênticos byte a byte aos respectivos binários preliminares. Use os ZIPs finais desta lista.
