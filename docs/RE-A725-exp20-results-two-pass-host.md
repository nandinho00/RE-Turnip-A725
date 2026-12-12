# Resultado da EXP20 e gravação Vulkan dos dois passes

## A/B de dispatch suspeito

No POCO F5, EXP20 ativo, modo SKIP 2, VkResult nativo 0 e ausência da asserção anterior confirmam que o pipeline voltou a completar a criação. O log contém 24 omissões do dispatch suspeito e oito capturas válidas dos três argumentos no contexto 19. Todas retornaram X=0, Y=1 e Z=1. O NIR e a desmontagem selecionada não mostram uma instrução atômica nativa de 64 bits nesse módulo. O congelamento reapareceu com EDEADLK mesmo com a ablação ativa e os oito readbacks de visibilidade controlados continuaram zerados. Não há page fault listado. Isso enfraquece a hipótese de que executar o shader 9491a5106b7f9d48 provoque diretamente a parada e preserva a investigação de outra causa.

## Identificação de 3821f1708a0b0239

O FNV-1 coincide exatamente com o SPIR-V capturado para DXIL f1d333f729a2ec15. O ponto de entrada no DXIL é `CubemapFilterCS`. Seu UAV u0 é `FilterdCubeMapOutput`, um RWByteAddressBuffer. A escrita é `rawBufferStore.i32`, largura de 32 bits. O shader também declara CubemapFilter, CubemapSetting, amostradores e o cubemap IBLCubemap. Não declara o UAV de visibilidade.

O descritor cobre [0, 2.095.104) na alocação compartilhada. A interseção com [524.288, 7.897.088) é de 1.570.816 bytes e com [589.824, 7.962.624) é de 1.505.280 bytes. Isso é sobreposição possível das vistas, não uma medida dos endereços realmente escritos. Os dois registros vieram de command buffers que também contêm o dispatch suspeito omitido e foram associados aos timestamps 38927 e 38937 por aquele marcador. As esperas com EDEADLK incluíram 38931, 38932, 38934 e 38935. Isso não vincula a invalidação ao filtro de cubemap nem demonstra execução concorrente da sobreposição.

## Integração Vulkan reutilizável

`tools/visibility/record_vulkan.h` agora escreve descritores set 3 para dois produtores e o resolver, inicializa a scratch e as vistas, sincroniza transferência com leitura/escrita de compute e fragment, e grava o dispatch de resolução entre os produtores e os consumidores. O teste local com uma tabela Vulkan simulada verificou o tamanho da união, os offsets de vista, os bindings, a inicialização, o tamanho do dispatch, as dependências e a rejeição de sobreposição entre scratch e saída. A correção do resolver em `tools/exp15/visibility_resolve.hlsl` evita ler ou gravar a saída de células sem contribuição e só grava quando melhora o máximo existente. O módulo de resolução foi recompilado e aceito pelo spirv-val para Vulkan 1.3.

O host fornece os VkBuffers reais, descritores compatíveis, pipeline de resolução e fila ordenada. As alocações e layouts de pipeline existentes do QSA ainda não foram substituídos. A primeira execução no jogo precisa de uma época que prove a propriedade do intervalo, a participação do fragment shader, e a posição de resolução antes do primeiro leitor. Os aliases observados com cubemap tornam inadequado resolver automaticamente a união inteira em qualquer visCopy. Nenhum pacote diagnóstico novo foi criado. A EXP20 existente se mantém como base, sem alterações de DEVICE_LOST, capacidades de GPU ou valores artificiais da saída.

## Validação do lote antes da EXP21

`tools/visibility/record_batch.h` liga o gravador Vulkan aos comandos de um
ciclo de visibilidade fornecido pelo adaptador. Os intervalos usam coordenadas
na alocação e uma identidade que inclui o ciclo de vida do binding. Isso
permite reconhecer uma SRV de outro VkBuffer como leitora dos mesmos bytes.
O lote inteiro é verificado antes da gravação. A inicialização deve cobrir a
união e preceder os produtores compute e fragment. Cada produtor recebe a
vista correspondente no set 3 após restaurar seu estado original. O resolver
roda fora de renderização, uma vez antes do primeiro consumidor. A gravação
restaura o estado do consumidor depois do resolver.

As dependências em torno da saída usam barreiras de memória Vulkan para cobrir
acessos através de objetos VkBuffer distintos. A dependência do scratch ainda
é restrita ao buffer auxiliar. Se um acesso de cubemap puder tocar a união no
lote, o lote é recusado inteiro. Um acesso idêntico em outra geração da
alocação também é recusado quando apresentado como consumidor. Limitar as
contribuições por comando é obrigatório para evitar que o jogo consuma o
resultado de uma resolução suprimida por overflow.

O teste em `tests/re9-trace/visibility_batch.cpp` executa o gravador com funções
Vulkan simuladas, os dois offsets vistos no jogo e uma SRV com VkBuffer
diferente. Verifica a ordem de gravação e a recusa antes de qualquer comando em
caso de alias de cubemap, geração incorreta da SRV, falta do produtor fragment,
resolução dentro de renderização ou capacidade insuficiente.

O adaptador real do QSA ainda precisa estabelecer a ordem de execução dos
comandos, incluindo inicialização e reutilização da memória, a cobertura das
versões compute e fragment efetivamente usadas, os bindings de todos os
consumidores, a compatibilidade de layout e o limite de contribuições do
fragment shader. Também precisa verificar `fragmentStoresAndAtomics` e manter
o scratch e os descritores vivos até a conclusão do lote. Os vínculos
observados nas capturas ainda não fornecem essas garantias. A EXP21 e o
controle por ADB permanecem fora do driver até que essas condições sejam
validadas. O resultado posterior de menu com o Visual C++ x64 instalado não
estabelece causalidade. O congelamento após o menu permaneceu.
