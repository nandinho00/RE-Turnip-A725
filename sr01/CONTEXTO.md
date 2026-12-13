# EXP21-SR01 · sincronização na saída de renderização suspensa

## Referência física e única mudança

Use a referência que recuperou a geometria sem fullsync: **EXP21 original + WRAP01 10701**, `local8`, ambos os skips em 1 e `VKD3D_RE9_STRICT_MESHLET=1`. A captura dessa rodada mostrou chão, paredes e escada, mas o KGSL interrompeu a GPU (contexto 23, status 00E61007), seguida de DEVICE_LOST no Vulkan. A variante IR3SYNC, isolada em outro ramo, não eliminou o timeout e congelou antes do gameplay nessa comparação.

O SR01 parte da árvore EXP21 recuperada em `76d3312a9b72f7b120a42d395a7fbdb2bd6570c1` e inclui **somente** o [backport Mesa 8a494f24](https://gitlab.freedesktop.org/mesa/mesa/-/merge_requests/45985) em `tu_cmd_buffer.cc`. Ao terminar um command buffer em uma cadeia de renderização suspensa/retomada, o Turnip original podia deixar pendentes operações de cache registradas antes do render pass. O backport as emite no fluxo original nesses dois estados, mantendo a emissão própria do render pass. A rota suspender/retomar é habilitada por padrão pelo VKD3D para MESA_TURNIP. Ainda não se sabe se a submissão específica que travou o RE9 percorreu esse caminho.

- Controle compilado do EXP21 bate byte a byte com o ELF distribuído: SHA-256 `096707e98bf2222006595df587fb2b867e44227cfef0f0432edd127b100d791c`.
- Variante ARM64 Android, NDK r29, mesmos SONAME e dependências: ELF SHA-256 `cc9fae522823f365766a70945ba5ed2e38de93b92f8ebe3942eca83386131c07`. O Build ID novo separa a identidade do cache do Turnip.
- O teste `check_sr_route.py` extrai a lógica de encerramento da fonte e compara a versão original e a corrigida (emissão simulada). A limpeza/espera sai no fluxo principal apenas nos casos relevantes; os demais estados e o fluxo do render pass preservam o comportamento. É prova de roteamento, não execução no hardware.
- Não inclui a4a7807c, não muda WRAP01, não força fullsync, não alarga barreiras de compute, não modifica kernel, preempção, watchdog ou zRAM.

## Investigações mantidas separadas

- **Argumentos indiretos:** numa lista D3D12 sintética com a GPU escrevendo os argumentos e o count, o WRAP01 entregou corretamente 2 grupos com INDIRECT_ARGUMENT (0x200), mas 0 com o estado válido combinado com NON_PIXEL_SHADER_RESOURCE (0x240). A checagem legada com igualdade permite que a preparação seja enviada antes da própria escrita. Com a checagem de presença do bit, os dois casos entregaram 2 grupos (32 verificações nativas, sem falhas). A correção foi validada separadamente e **não está neste ZIP**. Os logs do RE9 não informam se o jogo usou esse estado combinado.
- **AtomicUMax64:** os sete módulos reais do WRAP01 em duas passagens, com geometria sintética não vazia e descritores de teste, coincidiram com um cálculo independente em CPU. O caminho Atomic64 nativo do Lavapipe divergiu nessa bancada e não foi tratado como oráculo. As duas passagens continuam assumindo entradas, descritores e argumentos estáveis e ausência de observação concorrente do valor intermediário. Log de conclusão no RE9 não comprova conteúdo ou consistência da visibilidade na gameplay real.
- **IR3:** a correção upstream 046f0aea para atomics locais é diferente de a4a7807c. Os atomics dos sete módulos e do culling analisados operam em StorageBuffer, não em memória Workgroup. Ela não foi incluída sem evidência de que o shader responsável pela falha a exige.

## Um teste no POCO F5

Importe `RE-Turnip-A725-EXP21-SR01.zip` e selecione **RE-Turnip A725 EXP21-SR01** (212) no perfil do jogo. Troque apenas o Turnip, preservando WRAP01, `VKD3D_RE9_CULL01_BATCH=local8`, `VKD3D_RE9_STRICT_MESHLET=1` e os dois skips em 1. Não use fullsync. Reinicie o contêiner sem apagar o cache. Entre no mesmo save, veja se a geometria permanece e se passa da escada. Se congelar, não ajuste opções nem repita: volte ao EXP21 original com WRAP01 e informe o ponto alcançado.

[Hash do pacote](SHA256SUMS) · [Patch canônico](8a494f248a708673dad59b149132a700d07f8eb1.patch)
