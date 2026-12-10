# EXP24 Auto versus EXP20/21 Banner

A EXP24 mantém o acesso ao gameplay e não teve melhora visual perceptível
no teste relatado. Seu log confirma o carregamento de `EXP24 Rendering Fix`
via `hook_android_dlopen_ext`, mas também mostra carregamentos de EXP22 e
de `turnip27.0.0` no mesmo processo Android. A lista com `VK_KHR_swapchain`,
`VK_ANDROID_external_memory_android_hardware_buffer` e
`VK_EXT_queue_family_foreign` está atribuída a `Winlator_Renderer`.
Ela é a lista de extensões do renderizador do Ludashi registrada naquele
trecho. O log não contém a lista do `vkCreateDevice` do QSA, a enumeração
158/175 nem os valores das estruturas Features2 e Properties2 do jogo.

## Diferença nominal nas tabelas Turnip

As entradas abaixo foram comparadas em `get_device_extensions` das bases
Auto 844d7f8b8f e Banner 1c87c60187. O resultado é antes dos filtros de
plataforma, loader e WineVulkan. Há 22 novas entradas nesta tabela se forem
excluídas as duas Android que já eram definidas em outro trecho do Auto.
São 16 EXT/KHR e 6 GOOGLE/QCOM/VALVE.

| Grupo | Entradas novas na tabela Banner |
| --- | --- |
| Funcionalidades gerais, rasterização e memória | `VK_EXT_debug_marker`, `VK_EXT_depth_clamp_control`, `VK_EXT_device_memory_report`, `VK_EXT_primitive_restart_index`, `VK_KHR_depth_clamp_zero_one`, `VK_KHR_internally_synchronized_queues`, `VK_KHR_maintenance9` |
| Imagem, apresentação e plataforma | `VK_EXT_image_compression_control`, `VK_EXT_image_compression_control_swapchain`, `VK_EXT_present_timing`, `VK_GOOGLE_display_timing`, `VK_QCOM_image_processing`, `VK_QCOM_multiview_per_view_render_areas`, `VK_QCOM_multiview_per_view_viewports`, `VK_QCOM_rotated_copy_commands`, `VK_VALVE_buffer_device_address_allocation_alignment` |
| Shaders | `VK_EXT_shader_image_atomic_int64`, `VK_EXT_shader_subgroup_ballot`, `VK_EXT_shader_subgroup_vote`, `VK_EXT_shader_uniform_buffer_unsized_array`, `VK_KHR_shader_maximal_reconvergence`, `VK_KHR_shader_quad_control` |

Na FD725, a condição de atômicos de imagem de 64 bits e a de
`VK_QCOM_image_processing` são falsas no perfil base. `VK_EXT_present_timing`
depende de contador persistente que o perfil FD725 não define e
`VK_GOOGLE_display_timing` depende do WSI. `VK_EXT_shader_subgroup_ballot`
tem limite adicional de subgroup de 64 lanes, além de `has_getfiberid`.
O limite não deve ser inferido do nome da extensão. O controle de
alinhamento de alocação VALVE depende de suporte do KMD e a implementação
KGSL Banner inicializa `has_iova_align`. Copiar apenas a propriedade para
o Auto não reproduz o tratamento de alinhamento na alocação.

Também há mudanças de condições em extensões já existentes. São
`VK_EXT_global_priority`, `VK_EXT_global_priority_query`,
`VK_EXT_shader_viewport_index_layer`, `VK_EXT_subgroup_size_control`,
`VK_KHR_compute_shader_derivatives`, `VK_KHR_global_priority`,
`VK_KHR_maintenance4/5/6/7/8`, `VK_KHR_multiview`,
`VK_KHR_performance_query`, `VK_KHR_shader_float_controls2`,
`VK_KHR_shader_subgroup_extended_types`,
`VK_KHR_shader_subgroup_uniform_control_flow`, `VK_KHR_spirv_1_4`
e `VK_NV_compute_shader_derivatives`. As duas entradas Android passam
a ser inicializadas conforme disponibilidade do gralloc no Banner. As
condições e a lista permitida da plataforma impedem identificar
nominalmente as 17 extensões da interface só pela diferença das tabelas.

## Features2, limites e vínculo com o QSA

| Recurso | Resultado estático e evidência de execução |
| --- | --- |
| Descriptor buffer | Auto e Banner preenchem `descriptorBuffer`, `descriptorBufferImageLayoutIgnored` e `descriptorBufferPushDescriptors`. Capture/replay depende de `has_set_iova`. Os dois usam alinhamento de descriptor buffer de 64 bytes e alinhamento mínimo de SSBO de 4 bytes. Os tamanhos de descritor imagem e UBO são de 64 bytes e imagem mais sampler ocupa 128. O tamanho SSBO varia conforme o formato suportado pelo perfil, com a mesma fórmula nas duas árvores. O número de sets depende de `usable_sets`, que pode reservar um set interno. A diferença explícita de capture/replay é 0 → 8 bytes para buffer e 0 → 4 para sampler. |
| Descriptor heap | Nenhuma das duas tabelas anuncia `VK_EXT_descriptor_heap`. A EXP20 registrou no dispositivo instrumentado `descriptor_buffer=1 native_descriptor_heap=0`. Os logs históricos do QSA registram setup bindless com descriptor buffer. O nome D3D12 `AtomicInt64OnDescriptorHeapResourceSupported` refere-se à heap D3D12 e não prova uso de heap Vulkan. |
| Mesh e barycentrics | As tabelas não anunciam `VK_EXT_mesh_shader` nem `VK_KHR_fragment_shader_barycentric`. Logs históricos QSA mostram fallback de mesh ativado. Os módulos SPIR-V capturados não contêm `OpEmitMeshTasksEXT`, `OpSetMeshOutputsEXT` ou a extensão SPIR-V de barycentrics. Isso não exclui tradução desses recursos para outros caminhos. O VKD3D aberto tem uma opção de emulação de barycentrics sujeita a condições em `device.c`. A decisão do QSA fechado no RE9 não foi capturada. |
| IR3, subgroups e quad | As duas bases têm suporte de subgroups com configuração por estágio. A tabela Banner habilita as features quad control e maximal reconvergence conforme `has_getfiberid`; a FD725 tem essa propriedade. O frontend Banner traduz quad vote e modos de execução em informações NIR como `require_full_quads`. O VKD3D aberto consulta as duas features juntas antes de habilitar caminhos correspondentes na tradução. Presença dessa lógica no upstream não prova a mesma decisão no QSA. |
| Memória e execução compute | Ambas reportam 32 KiB de memória compartilhada de compute na FD725 e 65535 grupos por dimensão. A fórmula de invocações no Banner usa `tu_subgroup_size()`; os limites por dimensão são limitados pelo total de invocações. No Auto FD725 o limite por dimensão é 1024. A enumeração real deve confirmar máscaras de estágio/operação, tamanho de subgroup, limites por estágio e valores filtrados do descriptor buffer. |
| Atomics | Ambos permitem `shaderInt64` e deixam `shaderSharedInt64Atomics` falso. `shaderBufferInt64Atomics` depende de uma propriedade ausente na FD725. O QSA publica suporte D3D12 por emulação. A captura do produtor compute confirmou substituição do UMax64 por um AtomicLoad de resultado morto. O nosso UMax64 em dois passes continua dependendo do ciclo real de aliases e sincronização antes de ser ligado a essa tradução. |

Dos 1478 SPIR-V capturados anteriormente, todos declaram endereços físicos
de buffers, 1441 declaram indexação de descritores, 107 usam ballot e 13
contêm quad swap. Esses números medem módulos e não invocações. Nenhum
declara quad control ou maximal reconvergence KHR. Portanto o suporte real
a quad/reconvergência do Banner é uma linha investigável de portabilidade,
mas o corpus atual não justifica transplantá-lo para corrigir essa cena.
As funcionalidades reais de rasterização e WSI da tabela também exigem
prova de uso antes de portar. Descriptor heap, mesh e atômicos nativos
não são backports de um bit de feature para essa GPU.

## Captura comparável no WineVulkan

O executável Windows x64 `RE-A725-Vulkan-Caps.exe` consulta
`vulkan-1.dll` no mesmo contêiner usado pelo RE9. Enumera extensões com
specVersion, propriedades, limites e Features2 com as cadeias aplicáveis
para os recursos acima. Não cria dispositivo lógico. Assim a saída mede a
interface disponível ao cliente Wine e não o conjunto habilitado pelo QSA.

Abra o executável no Ludashi uma vez com EXP24 e uma com EXP20 ou EXP21.
Após cada execução renomeie `re9-vulkan-caps.txt`, gravado ao lado do EXE,
para indicar o driver. Se o Banner de 10/11/2026 ainda estiver disponível,
faça a terceira leitura com esse ZIP. Não é necessário abrir o jogo ou
mexer em propriedades ADB. `report_status=0` indica coleta completa.
O executável compilou e foi identificado como PE x64. A execução pelo
runtime do Ludashi ainda precisa ser confirmada.

A pergunta sobre o que o QSA efetivamente habilita exige interceptar
`vkCreateDevice` na cadeia do jogo. A captura confirma o redirecionamento
adrenotools e a presença de `libvulkan_renderer.so`. A build exata do
Ludashi continua pendente. Para localizar o ponto de interceptação pelo
CMD do Windows, use `adb shell pm path com.ludashi.benchmark` e
`adb pull "CAMINHO_RETORNADO_SEM_package:"` para cada APK. Inclua o runtime
do contêiner quando distribuído separadamente. Para comparação direta do
Banner 10/11, o ZIP original é necessário. O diretório interno
`turnip27.0.0` e a versão exibida não identificam o Build ID dessa biblioteca.
O teste no Banana Native indica relevância da base Banner, mas não identifica
qual comando ou recurso difere no RE9.

[Comparação binária anterior Auto/Banner](RE-A725-exp22-auto.md) ·
[Interceptação no Ludashi](RE-A725-exp21-interceptacao.md)

## Resultado medido no Ludashi

Os cinco relatórios terminaram com `report_status=0`, um dispositivo
Adreno 725, ID `0x07030002`, driver Mesa ID 18 apresentado como
`Wrapper driver`. EXP22/23/24 publicam Vulkan 1.3.335 e 150 extensões.
EXP21s e o Banner 10/11 publicam Vulkan 1.3.368 e 162 extensões.
As três EXP Auto têm o mesmo conjunto de extensões e os mesmos valores
consultados, exceto pipelineCacheUUID. A mesma equivalência vale entre
EXP21s e Banner 10/11. Isso compara a interface, e a diferença de cache
UUID distingue as compilações. Nenhuma das 150 extensões do Auto some.

A diferença nominal de 12 extensões visíveis pelo EXE é:

- `VK_EXT_debug_marker`
- `VK_EXT_depth_clamp_control`
- `VK_EXT_image_compression_control`
- `VK_EXT_shader_subgroup_vote`
- `VK_EXT_texture_compression_astc_hdr`
- `VK_KHR_compute_shader_derivatives`
- `VK_KHR_shader_maximal_reconvergence`
- `VK_KHR_shader_quad_control`
- `VK_KHR_shader_relaxed_extended_instruction`
- `VK_QCOM_multiview_per_view_render_areas`
- `VK_QCOM_multiview_per_view_viewports`
- `VK_QCOM_rotated_copy_commands`

A presença no fonte não implica presença no WineVulkan. Por exemplo Auto
já tem entradas para KHR compute derivatives e relaxed extended instruction,
mas esses nomes não aparecem na sua enumeração. `VK_NV_compute_shader_derivatives`
já aparece no Auto. O VKD3D aberto prefere KHR quando disponível e usa NV
como alternativa, portanto a diferença pode mudar o SPIR-V escolhido
mesmo quando ambas as bases suportam derivadas. Os relatórios não
registram se o QSA usa esse caminho no RE9.

| Campo consultado | Auto EXP22–24 | Banner EXP21s e 10/11 |
| --- | --- | --- |
| ASTC HDR, multiview Geometry Shader, quad em todos os estágios | falso | verdadeiro |
| Quad control e maximal reconvergence | extensão ausente | ambos verdadeiros |
| Máximo de vistas multiview | 16 | 6 |
| Estágios para exigir tamanho de subgroup | 0x7fffffff | 0x30, fragment e compute |
| Componentes de entrada de fragment shader | 124 | 128 |
| Bytes de capture/replay de descritores buffer e sampler | 0 e 0 | 8 e 4 |
| Subgroup padrão e intervalo | 128, 64–128 | 128, 64–128 |
| Bindings de descriptor buffer, alinhamento, SSBO robusto | 7, 64 bytes, 128 bytes | iguais |
| Atomics Int64 em buffer e shared | 0 e 0 | 0 e 0 |

ASTC HDR é uma diferença real de capacidade exposta no aparelho. Sua
relevância depende de identificar imagens ASTC HDR no jogo ou no wrapper.
As opções de derivadas e quad/reconvergência afetam a tradução e têm
precedência como hipóteses de shader. Nenhuma das capturas comprova
aplicação dessas opções pelo QSA. O próximo dado que separa essas
hipóteses é o conjunto pedido em vkCreateDevice e o SPIR-V emitido para
a mesma cena em Auto e Banner. A equivalência do Banner 10/11 com EXP21s
nas consultas não demonstra equivalência no código de renderização.
