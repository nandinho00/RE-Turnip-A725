# EXP20 Pipeline Return Fix

## Causa encontrada na EXP19

Os arquivos completos mostram dois cenários para o mesmo módulo `9491a5106b7f9d48`:

| Processo | Seleção nativa | Asserção Wine |
| --- | --- | --- |
| 21806 | 22:09:19.043, cache miss, variante compilada | 22:09:19.044 |
| 26977 | 22:14:25.744, cache hit, variante em cache | 22:14:25.745 |

A última mensagem relevante é `ir3-selected`. Não há `RE9IR3` nem `ablation-suspect` depois. O modo SKIP foi ativado, mas sua intervenção existe no wrapper de `CmdDispatchIndirect`; a falha observada é anterior, na criação do pipeline. Os contextos observados mantiveram contagem zero de erros de espera e submissão. A EXP19 não mostra que o dispatch foi omitido nessas duas execuções.

A EXP18 limitava a auditoria a metadados (instrlen, hashes, cache e contadores NIR). A EXP19 acrescentou a chamada `ir3_shader_disasm(v, v->bin, ...)` depois de `tu_append_executable`. A função usa `so->ir`, inclusive `ir->compiler`, e pressupõe que a IR de compilação esteja viva. A compilação IR3 fecha a variante destruindo `v->ir` e zerando o ponteiro. A deserialização também não recria essa IR. Assim, a função inserida na EXP19 pode dereferenciar um ponteiro nulo nos dois casos, exatamente entre as mensagens observadas. A repetição de `ir3-selected` vinha de aplicação repetida do gerador, não de evidência de dois retornos do thunk.

No WineVulkan 10 de referência, `loader_thunks.c` chama `UNIX_CALL` e testa seu `NTSTATUS`; o `VkResult` fica separadamente em `params.result`. O thunk Unix grava o retorno nativo em `params.result` e, ao completar normalmente, retorna `STATUS_SUCCESS`, mesmo se o Vulkan retornou erro. Os anexos não expõem o NTSTATUS numérico nem um VkResult nativo dessa chamada. A falha do desmontador é um defeito concreto coerente com os logs, não uma prova do código exato que a bridge do Ludashi retornou. A asserção do msvcrt não é evidência de dependência Visual C++ ausente.

- [WineVulkan 10, lado PE](https://github.com/wine-mirror/wine/blob/wine-10.0/dlls/winevulkan/loader_thunks.c)
- [WineVulkan 10, lado Unix](https://github.com/wine-mirror/wine/blob/wine-10.0/dlls/winevulkan/vulkan_thunks.c)

## Correção e teste

A EXP20 decodifica só a ISA residente por `ir3_isa_disasm`, com a geração do compilador do dispositivo e tamanho limitado/verificado. A instrumentação da variante não acessa `v->ir`. O marcador `pipeline-native-return` registra o VkResult original do lote de criação, antes de devolvê-lo ao Wine. O retorno fica inalterado. Todas as formas de ablação e readback da EXP19 permanecem disponíveis. Use QSA b0d014f e shader mode off, sem ativar visCopy skip. Com o Ludashi fechado:

```sh
adb shell setprop debug.re9vis.shader off
adb shell setprop debug.re9vis.skip 0
adb shell setprop debug.re9vis.indirect skip
adb logcat -T 1 -v threadtime -s RE9KGSL:V RE9EXP20:V RE9IR3:I RE9SPV:I System.out:I "*:S" > re9-exp20.txt
```

Faça uma tentativa de entrar no gameplay. `pipeline-native-return result=0` confirma o retorno Vulkan nativo normal; `ablation-suspect` confirma que o jogo chegou ao ponto de omissão. O pacote foi compilado e verificado para ARM64. A correção da asserção no aparelho ainda precisa desse teste. Mesmo com a asserção eliminada, o congelamento KGSL das versões anteriores pode reaparecer.

## Preparação do UMax64 em dois passes

O novo helper host `visibility_scratch.h` deriva a configuração e os dois parâmetros de vista já aceitos pelo gerador dos produtores. Para os intervalos observados e uma capacidade ilustrativa de um milhão de nós, valida uma scratch de 15.719.184 bytes, das quais 3.719.168 são cabeças de lista, e os deslocamentos canônicos 0 e 8.192. Rejeita capacidade zero, cruzamento de alocações, buffers acima do limite do dispositivo e estouro de offset uint32. O teste local validou esses casos com o layout observado. O helper não ativa a redução. O host ainda precisa comprovar a época, fazer a inicialização, vincular a scratch e ordenar os produtores compute/fragment e os consumidores.
