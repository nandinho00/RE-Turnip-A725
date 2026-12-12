# EXP16. Correção EXP15 e correlação KGSL

## Resultado da captura EXP15

O monitor do contexto 19 mostrou `consumed=40286`, `retired=40285` e `last=40294` às 20:04:43.973. A assinatura SPIR-V `9491a5106b7f9d48` foi registrada na CPU às 20:04:43.687 ao gravar um dispatch indireto. As esperas falharam às 20:04:45.714–717 para os timestamps 40293 (duas vezes), 40294 e 40286. O estado amostrado depois tornou-se drenado e permaneceu estável por 166 segundos. Não havia vínculo nativo entre a gravação do shader e esses timestamps na EXP15. O endereço de command buffer já tinha sido reutilizado em submissões anteriores.

Na árvore KGSL 5.10 de referência para Xiaomi SM8450, `adreno_drawctxt_wait()` retorna `-EDEADLK` para contexto invalidado, antes ou durante a espera. `adreno_drawctxt_invalidate()` marca o contexto, escreve o último timestamp no memstore para ambas as fronteiras, descarta trabalho enfileirado e acorda quem espera. Por isso o salto a `retired=40294` pode refletir invalidação, não execução dos comandos. O código exato da ROM pode ter diferenças. A EXP16 conserva o retorno de perda de dispositivo do Turnip. Os logs do Wine mostram a espera da thread 00fc pela seção crítica da thread 01a8 antes dos avisos de desconexão X11. A espera CPU é um sintoma adicional e não identifica o motivo da invalidação.

- [KGSL 5.10 de referência, espera e invalidação](https://github.com/LineageOS/android_kernel_xiaomi_sm8450/blob/lineage-22.2/drivers/gpu/msm/adreno_drawctxt.c#L140)
- [Versão 5.10 da árvore](https://github.com/LineageOS/android_kernel_xiaomi_sm8450/blob/lineage-22.2/Makefile#L1-L5)

O hash suspeito não aparece nos 1.478 SPIR-V originais, nem ao reproduzir isoladamente ou em conjunto as mudanças conhecidas do QSA (`UMax` para leitura atômica e `NonUniform` para `Volatile`). O método reproduz o hash conhecido `a364b03f109a0ac2` de controle de EXP14. A assinatura `atomic64=1` engloba leituras e operações de escrita, e `cas32=0` não identifica qual opcode restou. A EXP16 captura o módulo exato sob `RE9SPV` e emite até 48 linhas `suspect-submit` contendo contexto, timestamp KGSL e command buffer. Uma correspondência coloca o shader no lote, sem atribuir por si só o fault a uma instrução.

## Redução em dois passes

Os 24 vínculos do produtor compute reparado mostraram a mesma alocação Vulkan e a faixa de 7.372.800 bytes no offset 524.288 que o primeiro visCopy leu. O segundo visCopy observado mais tarde nas mesmas rotinas teve uma faixa do mesmo tamanho começando em 589.824, a 64 KiB de distância. Os oito readbacks válidos cobrem janelas amostradas do primeiro intervalo. O vínculo confirma a primeira associação em gravação e não cobre ambas as faixas, todos os produtores ou o ponto de sincronização.

O gerador `tools/exp15/producer_two_pass.py` agora transforma cada um dos três produtores compute originais e o fragment shader, além do compute QSA recuperado. No fragment, célula `%75` e par `%53` vão para o mesmo esquema de scratch que o compute. Helper invocations saem antes de reservar nós. A reserva usa CAS32 saturante em vez de permitir wrap. Em capacidade esgotada ou célula fora de faixa, um flag impede o resolve parcial. Os cinco módulos e o resolver passam no `spirv-val` para Vulkan 1.3, sem `Int64Atomics`. A execução na Adreno e a ligação pelo host ainda faltam.

Ativar exige reservar o set 3 para a scratch, ligar cada faixa exata de saída no resolver e inicializar a lista antes da primeira escrita da época. A dependência de escrita deve incluir compute e fragment antes do resolve e o resolve deve preceder os consumidores competentes. A coincidência do primeiro descritor não estabelece fronteiras de época ou a dependência fragment → resolve. A EXP16 não ativa a redução no jogo. Ela preserva a correção SPIR-V já implantada na EXP15, sem suprimir o shader desconhecido.

## Captura focada

Importe a EXP16 e mantenha QSA b0d014f no kernel 5.10. Feche completamente o Ludashi, retire `TU_RE9_VIS_SKIP=1` se configurada e execute no PC:

```sh
adb shell setprop debug.re9vis.skip 0
adb logcat -T 1 -v threadtime -s RE9KGSL:I RE9EXP16:I RE9SPV:I "*:S" > re9-exp16.txt
```

Inicie o jogo e tente entrar no gameplay. Pare a captura 30–60 segundos depois de o carregamento travar. Se houver acesso permitido ao log de kernel, capture também o trecho KGSL do mesmo teste. O corpo SPIR-V pode ser recuperado com `python3 tools/exp14/reassemble.py re9-exp16.txt suspect.spv --hash 9491a5106b7f9d48`.
