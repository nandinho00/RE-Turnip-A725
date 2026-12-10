# Integração experimental de Turnip e VKD3D na FD725

## Revisões e resultados

- Turnip EXP10 usa Mesa Banner `1c87c60187064c60a10378fa79e20debf0941f97` e preserva o backport NIR FP16 da EXP07. O caminho de emissão de cache da FD725 inclui limpeza e invalidação completas nos mesmos pontos de `TU_DEBUG=flushall`. Essa mudança isola a observação de congelamentos sem forçar sysmem nem alterar o layout dos alvos. Pode aumentar o custo de sincronização e não testa se os comandos enviados pelo VKD3D contêm as dependências corretas.
- VKD3D-Proton upstream `91320c71a02fcd8852d427c73c8e7cd2351cdb14`, com dxil-spirv `7ce4a2d2aae92fd4a078c10a59178bafa0668af0`. O patch em `patches/vkd3d/` devolve o índice de descritor interno ao heap se falhar a expansão do vetor do alocador e retorna o sentinel que aciona o fallback existente. Antes, o código escrevia no vetor mesmo após falha de alocação. Um teste isolado com injeção de falha exercitou heap esgotado, falha de alocação com devolução do índice e sucesso. O aviso normal de pressão de descritores apenas informa fallback e não comprova falta de memória nem explica as faixas.
- O hash `b0d014f9f124be4` do QSA não foi localizado no upstream nem na busca pública por commit. O WCP fornecido contém DLLs e manifesto, sem fonte. O log anuncia emulação, mas por si só não comprova que cada operação do DXIL recebe semântica completa. O patch do VKD3D foi desenvolvido sobre o upstream identificado.

## Diferenças da pilha

| Área | Mesa Banner na FD725 | Comparação e consequência |
| --- | --- | --- |
| Atomic64 | Gen1, sem os bits de hardware para Atomic64 SSBO e imagem. `shaderSharedInt64Atomics` é falso no Turnip. | FD735 usa Gen2, com Atomic64 SSBO e imagem. O lowering NIR de aritmética para compare-and-exchange de 64 bits ainda depende de uma primitiva de 64 bits válida. |
| Descritores | `VK_EXT_descriptor_buffer` e `minStorageBufferOffsetAlignment=4` na revisão consultada. | O VKD3D upstream exige também `shaderBufferInt64Atomics` para anunciar D3D12 OPTIONS11. Esse campo da heap D3D12 é distinto da extensão Vulkan `VK_EXT_descriptor_heap`. Pressão de índices de descritor interno deve ser observada separadamente. |
| Tiles e UBWC | FD725 usa quatro CCUs, alinhamento de tile 64×32 e `QCTDD09112208`. | FD735 usa três CCUs, alinhamento 96×32, registradores distintos e o perfil Gen2, incluindo compatibilidade UBWC adicional. Copiar o perfil de um chip para outro mudaria o layout e a programação de hardware. |
| Mesh e subgroup | Há controle de tamanho de subgroup, mas a EXP10 não aplica a série de patches mesh A8xx. | Uma tradução mesh para compute exige também saída de primitivas, payload, sincronização e integração do draw. A largura de subgroup anunciada pelo wrapper deve ser medida no driver efetivo. A lógica de subgroup de outro chip não demonstra execução equivalente. |
| Sincronização | EXP10 exercita a política cache clean/invalidate do Mesa Banner especificamente na FD725. | Isso testa uma combinação relatada de congelamento, mas não substitui as barreiras Vulkan entre produtor e consumidor e não identifica uma falha de kernel. |

## Emulação verificável de escopo limitado

`tests/atomic64/split_counter.hlsl` acumula somas módulo 2⁶⁴ usando somente dois `InterlockedAdd` de 32 bits. A palavra baixa é atualizada atomicamente. O valor baixo anterior determina o carry, que é incluído na soma atômica da palavra alta. A soma final independe da ordem das atualizações. O teste usa disputas entre 4.096 invocações, três estados iniciais e casos com carry e wrap de 64 bits.

O contrato permite observar o par apenas após o despacho terminar e após a sincronização apropriada. O teste não lê o valor durante a disputa. Não há um ponto único de linearização para o par completo, portanto ele não pode substituir loads, compare-and-swap, min/max, operações com retorno do valor antigo, nem uma soma cuja publicação deva ser atomicamente observável por outros shaders. A aplicação precisa conhecer o contrato do contador. A ausência de usos locais do retorno em DXIL é insuficiente para inferir o padrão para todos os aliases ou despachos. Locks com spin em GPU também exigem garantia de progresso entre invocações, que não se deve presumir.

O probe usa um SSBO normal e não ativa recursos Atomic64 no dispositivo. Ele fornece um caso para testar a cadeia HLSL → DXIL → VKD3D → SPIR-V → Vulkan sem alterar a exposição D3D12/Vulkan. Os shaders do RE9 e sua sequência real de descritores ainda não foram capturados. É prematuro substituir suas operações pelo probe.

## Reproduzir

A partir deste checkout, com o VKD3D upstream na revisão acima, aplique o patch de descritores e inicialize seus submódulos recursivamente. Configure o build Linux com Meson e compile com Ninja. São necessários WIDL, DXC, SPIRV-Tools e o loader Vulkan Linux.

```sh
meson setup /tmp/vkd-native /path/to/vkd3d-proton -Dbuildtype=release -Denable_tests=false -Denable_extras=false
ninja -C /tmp/vkd-native
bash tests/atomic64/build.sh /path/to/vkd3d-proton /tmp/vkd-native /tmp/re-a725-probe
/tmp/re-a725-probe/run-counter /tmp/re-a725-probe/split-counter-vkd3d.spv
```

O executável Android do probe requer um contexto no aparelho que carregue o driver pretendido. Ele imprime o dispositivo Vulkan selecionado. Um teste via shell que use o driver Android padrão valida esse driver, mesmo se o gerenciador do jogo estiver configurado com Turnip. O resultado em Lavapipe serve de controle e não demonstra que uma Adreno execute o caso corretamente.

## Validação desta rodada

- O Turnip EXP10 recompilou para Android AArch64 com NDK r29 e o ZIP passou em `unzip -t`. O teste real dos congelamentos e da imagem na FD725 permanece pendente.
- O VKD3D upstream com o patch compilou as bibliotecas Linux. O teste isolado de alocação confirmou o comportamento de fallback com injeção de falha. Essa build Linux não substitui o WCP QSA do aparelho.
- O DXC gerou DXIL e o compilador de shaders do VKD3D converteu o DXIL em SPIR-V 1.6. O `spirv-val` aceitou o shader para Vulkan 1.3. A inspeção confirmou dois `OpAtomicIAdd` de 32 bits, sem as capacidades `Int64` e `Int64Atomics`. A execução Vulkan pelo Lavapipe passou nos três casos, incluindo overflow. O runner AArch64 também compilou. Ainda não houve execução do probe na FD725 ou FD735.
