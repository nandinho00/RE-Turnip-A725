# Resultados da EXP14 no kernel 5.10

## Carregamento e perda de dispositivo

No processo Android 20269, o contexto 24 tinha 16 timestamps pendentes às 19:37:03.720. Às 19:37:06.722 estava drenado e o contador de erros de espera já havia aumentado de zero para quatro. O monitor não viu novas entradas de submissão nesse contexto pelos 301 segundos seguintes. Houve 53.026 chamadas retornadas em 53.026 entradas e o último timestamp publicado, 38.431, foi aposentado. A captura não mostra reset ou falha de submissão no contexto observado.

No VKD3D há seis retornos `VK_ERROR_DEVICE_LOST` em `vkd3d_wait_for_gpu_timeline_semaphore`. A referência VKD3D mostra que a mensagem registra o retorno de `vkWaitSemaphores`. Esse texto não identifica a falha inicial, e as linhas do QSA não têm relógio que as associe individualmente ao logcat. O Turnip KGSL pode transformar `EDEADLK`, `EPROTO` ou `ENOENT` do ioctl de espera em perda de dispositivo. O contador da EXP14 agrupa erros e omite o errno.

O log Wine mostra falhas ao criar `winegstreamerstepper` e, mais adiante, troca da swapchain para `OUT_OF_DATE`, desconexão X11 e acesso a mutex destruído. Falhas de mídia merecem investigação no carregamento. A sequência X11 e mutex tem sinais de encerramento. Esses logs não registram o instante da ação de fechar o jogo no mesmo relógio do KGSL, então identificar o errno e o primeiro erro continua necessário. O contexto observado concluiu suas submissões e ficou ocioso, em vez de mostrar trabalho pendente travado.

## Produtor

O prefixo do logcat consumiu parte dos registros de 512 bytes. Alguns fragmentos contêm uma quantidade ímpar de dígitos hexadecimais. Recuperei os sufixos pelo SPIR-V original de 15.672 bytes, com uma substituição adicional demonstrável de `NonUniform` por `Volatile` no operando em `0x5f4`. O módulo final retornou exatamente a impressão FNV-1 `a364b03f109a0ac2` emitida pela EXP14. A comparação não depende de aceitar uma concatenação truncada.

- Em `0x3b0c`, o QSA substitui `OpAtomicUMax %ulong %656 %uint_1 %uint_0 %633` por `OpAtomicLoad %ulong %656 %uint_1 %uint_0`, seguido de `OpNop` para manter o tamanho.
- O eventual destino da operação original continua sendo a cadeia de ponteiros para o UAV selecionado por push constant no conjunto 2, binding 0. O valor candidato `%633` deixa de ser consumido pela operação e o resultado da leitura `%657` fica sem uso. Essa tradução não grava o máximo no buffer.
- A capacidade `Int64Atomics` permanece. O detector anterior só verificava determinados mutadores e por isso ignorou a leitura atômica de 64 bits.
- Catorze decorações `NonUniform` viraram `Volatile`. `spirv-val --target-env vulkan1.3` rejeita o módulo na primeira dessas decorações porque o alvo não é uma declaração de objeto de memória. Essa falha não está ligada a um ioctl específico.
- O controle de cópia passou nas oito amostras e 1.024 elementos retornaram zero. As leituras ocorreram entre 19:36:19.534 e 19:36:19.840 no primeiro intervalo identificado. O segundo intervalo surgiu mais tarde, às 19:37:03.357, depois de esgotada a cota. Os zeros são observações reais nessas janelas e consistentes com uma contribuição omitida, sem provar que todo o buffer permaneceu zerado.

Correções locais reduzem o tamanho dos fragmentos do dump, fazem o leitor rejeitar fragmentos truncados, reconhecem `OpAtomicLoad` de 64 bits e registram o errno antes de sua tradução em perda do dispositivo. Nenhuma capacidade Vulkan ou política de cache foi alterada. Essas mudanças corrigem a evidência coletada e não justificam uma build anunciada como correção do gameplay.
