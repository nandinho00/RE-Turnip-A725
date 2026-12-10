# EXP21 Gameplay Compatibility

A EXP21 parte da EXP20 em Mesa Banner 1c87c60187. A prioridade é abrir o
gameplay no QSA b0d014f com a ROM atual. As alterações de UMax64, o coletor
ADB e a estratégia de interceptação continuam disponíveis no workspace.

## Mudança aplicada

Na EXP20, shader_mode=0 e indirect_mode=0 ainda deixavam ativos os
readbacks de visCopy. Cada readback aloca e mapeia um BO de staging,
retém uma referência ao BO original e adiciona limpeza de caches, WFI,
CP_MEMCPY e CP_WAIT_MEM_WRITES ao command buffer do jogo. Também há
consultas extras de timestamps KGSL para validar a cópia. Embora o
readback não grave no buffer de visibilidade, ele muda a execução da GPU.

Por padrão, a EXP21 usa a tabela de dispatch nativa, pula os hooks de
readback, preenchimento e auditoria NIR/IR3, e mantém o modo de reparo em
zero. Conserva o ajuste de cache FD725 e a correção FP16 da EXP10, as
capacidades Vulkan e o tratamento de erro KGSL. A instrumentação da EXP20
fica disponível por debug.re9vis.trace=1 para comparações deliberadas.
A remoção dessa intervenção é a mudança funcional testada. Os logs
existentes não demonstram que ela seja a causa do EDEADLK.

## Comparação com a base antiga

O commit exato do Turnip Auto 844d7f8b8f do fork PixelyIon continua ausente.
O espelho público não reconhece o commit. Mesa 26.0.0 oficial serviu como
controle de fonte, sem equivalência presumida com o Auto.

| Caminho | Diferença verificada entre Mesa 26.0.0 oficial e Banner |
| --- | --- |
| IR3 | Opções de lowering de conversões tipadas, mudanças no cálculo de branch stack e controle de wave. Na EXP20 os acréscimos a tu_pipeline analisam NIR e desmontam a ISA residente. Em shader mode 0 não reescrevem os shaders. |
| Sincronização | Banner muda as regras de cache/blit e os caminhos de renderização GMEM, incluindo espera por eventos de render backend. O patch EXP10 força limpeza/invalidação ampla no chip ID alvo. |
| Memória | O caminho KGSL para IOVA solicitada usa mmap com MAP_FIXED_NOREPLACE no Banner e verifica o endereço retornado. Há também mudanças nas escolhas de memória mapeada. O readback acrescido pela EXP20 tinha seus próprios BOs e referências. |
| Submissão | Banner separa polling de timestamp aposentado e espera bloqueante. A fusão de syncobjs e a propagação de erros de criação e importação de fences mudaram. O código Banner converte EDEADLK em perda de dispositivo. A EXP21 preserva essa conversão. |

No código KGSL 5.10 disponível, EDEADLK pode indicar que o contexto foi
invalidado durante a espera. Os waits com erro e a fila posteriormente
drenada não apontam para um shader culpado. O APK do Ludashi é dispensável
para este teste. Para uma comparação binária direta, interessa o ZIP
Auto original que conseguiu entrar no gameplay.

## Teste no CMD do Windows

Importe o ZIP da EXP21 e selecione-o no contêiner com QSA b0d014f.
Com o Ludashi fechado, execute:

```bat
adb shell setprop debug.re9vis.trace 0
adb logcat -T 1 -v threadtime -s RE9EXP20:I RE9KGSL:I "*:S" > re9-exp21-gameplay.txt
```

Abra o jogo e tente entrar no gameplay uma vez. Se parar, aguarde
90 segundos e finalize o log com Ctrl+C. O marcador esperado é
EXP21 GAMEPLAY ACTIVE e trace=off. O marcador usa a tag RE9EXP20 para
reaproveitar a seleção do logcat. Registre se chegou ao gameplay mesmo
com defeitos gráficos. O ZIP e o ELF ARM64 foram verificados no Cloud.
Essa execução específica no POCO F5 permanece pendente.

## Resultado no POCO F5

O log confirma EXP21 com trace=off e nenhuma execução de readback. Às
04:54:38.245 o contexto 19 tinha 16 timestamps pendentes, com retired=39401,
consumed=39402 e last=39417. Os primeiros EDEADLK chegaram às 04:54:39.916,
com alvos 39402, 39409 e 39410 no mesmo grupo de falhas. Há oito linhas
timestamp-failure e apenas quatro erros de espera no contador, pois a
implementação registra a mesma falha em dois pontos. O relatório de fault
KGSL ficou indisponível com errno=22.

Às 04:54:41.246 o contexto já estava drenado, com retired=last=39417,
pending_ts=0 e inflight=0. As 54.427 chamadas de submissão haviam
retornado e não ocorreram novas chamadas por 93 segundos até a última
linha. Os contadores de falha de submissão, timeout e reset ficaram
zerados. O log não identifica um comando causador nem a cena exibida.
A falha se reproduz com os readbacks e a auditoria desligados.
