# RE9: contrato de visibilidade e redução em dois passes

## Evidência no POCO F5

O `probe-umax.txt` anexado confirma 128/128 rodadas e `Overall: PASS` com Turnip ID 18, Mesa `1c87c60187` e Adreno 725. A captura de tela confirma os quatro casos no driver proprietário Qualcomm ID 8. Ambos mantêm Atomic64 de buffer desabilitado. Isso valida o algoritmo indexado sob o contrato do Probe03. O formato da EXP10 não foi alterado e os probes anteriores não precisaram ser repetidos.

## Contrato visto nos shaders reais

| Papel | Observação no DXIL |
| --- | --- |
| Produtores compute e pixel | Os quatro escrevem por `UMax` em `RWVisibilityStructuredBuffer`, UAV `u0, space0`, com stride de 8. O valor anterior está sem uso. Os produtores empacotam um par ordenado em um valor unsigned de 64 bits. |
| Consumidores candidatos | Os dois `visCopy` leem o par de `VisibilityStructuredBuffer` em `t0` e escrevem em `RWDepthVisibilityBuffer`. Um deles trata zero como sentinela e compara a segunda palavra com a do destino. |
| Inicialização, identidade e barreiras | Os shaders não contêm os comandos de criação, clears, aliasing, bind nem sincronização de recursos. Os logs anexados também não registram esses comandos. O uso de zero pelo consumidor sugere uma sentinela, mas não confirma valor, momento ou mecanismo de inicialização. |

O contrato do Probe03 não pode ser atribuído aos shaders reais. Os candidatos reais são calculados por invocações, e os consumidores candidatos esperam ler diretamente um par com stride de 8. Para vincular o produtor ao consumidor, é necessário um trace de um frame com o recurso e intervalo de bytes dos descritores UAV/SRV, valor e momento da inicialização e sequência de draw/dispatch, clear, copy e barreiras até `visCopy`. O trace precisa incluir o draw do produtor pixel. Se o ambiente usa uma GPU com Atomic64 nativo como referência de captura, confirme que o jogo usa os mesmos hashes de shaders e layout.

## Alternativa funcional testada

`tests/atomic64/visibility_umax.hlsl` implementa produtores compute e pixel de referência e um pass compute de resolução. Cada produtor reserva um nó único via atomic add de 32 bits e publica o índice via atomic exchange na cabeça da célula. Cada nó guarda o par candidato e o link anterior. Nenhum produtor lê os nós e a publicação do índice não é uma autorização para leitura simultânea. Depois de uma barreira que torna as escritas visíveis, uma invocação por célula percorre sua lista e materializa o máximo unsigned de pares completos no mesmo layout final de 8 bytes. A ordem da lista não altera o resultado. Em caso de overflow, um flag impede todo o pass de resolução, preservando o conteúdo inicial. O teste usa um limite de invocações que impede wrap do alocador. Uma eventual integração precisa impor um limite equivalente e decidir como tratar overflow antes que consumidores usem o resultado.

Os três shaders passaram por DXC, tradução no VKD3D de referência e validação SPIR-V. O shader pixel foi compilado como Fragment e a escrita na lista usa somente atomics de 32 bits. A execução compute → barreira → resolve no Lavapipe passou com saída inicializada a zero, máximos iniciais maiores, célula sem contribuição e overflow. Não houve execução gráfica do produtor pixel nesta etapa. A integração exige uma barreira que cubra escritores compute e fragment e uma dependência do resolve até os consumidores, de acordo com a sincronização observada no RE9.

### Reproduzir no host

```sh
DXC=/caminho/dxc bash tests/atomic64/build.sh /caminho/vkd3d-proton /caminho/build /tmp/visibility visibility
/tmp/visibility/run-counter /tmp/visibility/visibility-producer-vkd3d.spv visibility /tmp/visibility/visibility-resolve-vkd3d.spv
```

O fixture usa um único SSBO de teste com contador, heads, saída e pool de nós. Ele verifica o algoritmo e o layout final do par. Uma implementação de jogo precisa controlar a alocação temporária, a inserção dos passes, a compatibilidade dos acessos e a capacidade máxima. As DLLs ARM64X/ARM64EC de referência continuam preservadas. Não foi gerado WCP, pois um WCP agora executaria o caminho antigo ou teria de assumir o contrato de recursos sem evidência.

## Limites da integração na EXP22

A variante de dois passes recupera o índice e o candidato na versão QSA
compute a364b03f109a0ac2. Os outros dois compute e o fragment
a6abd6924b9550dc têm variantes geradas a partir dos módulos originais
capturados. Isso ainda não identifica a versão efetivamente criada pelo
QSA para cada draw/dispatch na EXP22.

Há uma incompatibilidade concreta entre o gravador disponível e o
caminho descriptor buffer. O [gravador](../tools/visibility/record_batch.h)
usa VkDescriptorSet clássico no set auxiliar 3 dos produtores. Um pipeline
layout que contém sets criados com DESCRIPTOR_BUFFER_BIT_EXT exige que
todos os sets do layout usem a mesma modalidade. Esses layouts não aceitam
alocação de VkDescriptorSet. Assim, no pipeline descriptor buffer do QSA,
o set auxiliar precisa de layout, memória de descritores, encoding e
binding de offset compatíveis. Também é necessário preservar as
vinculações originais dos consumidores. O resolver pode manter um layout
próprio. [Vulkan VUID 08008 e 08009](https://docs.vulkan.org/spec/latest/chapters/descriptorsets.html#VUID-VkPipelineLayoutCreateInfo-pSetLayouts-08008)

Mesmo com essa adaptação, o contrato que o gravador exige não está
presente na captura existente. O timestamp 21522 contém dois grupos
compute → barreira → visCopy, ambos no intervalo [524288, 7897088) da
geração 43 na execução Banner. Nenhum grupo associa o fragment UMax64.
O draw a0fa9c9f73720147 pertence a drawMaterialID, usa atomics de 32 bits
e foi submetido depois dos consumidores iniciais. O fill histórico não
estabelece a última escrita antes de nenhum grupo. Os escritores que
reutilizam a alocação incluem CubemapFilterCS. A sobreposição observada
impede assumir que a união de duas vistas permanece reservada ao UMax64
ao longo de um frame.

A correção exige submeter o lote original ou o lote completo modificado.
Trocar o primeiro produtor antes de demonstrar que a contribuição será
resolvida antes do consumo pode perder todas as contribuições desse
produtor. Uma versão parcial baseada no timestamp, no endereço observado
ou no primeiro leitor não atende ao contrato. A EXP22 e a EXP21 continuam
preservadas e não foi gerado um novo ZIP.
