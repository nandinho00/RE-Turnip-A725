# RE9: Atomic64 na captura de 7 de dezembro

A captura do Winlator Ludashi foi analisada com DXC e decodificação independente do SPIR-V. O log do VKD3D abriu normalmente como UTF-8 com CRLF e identifica QSA `b0d014f9f124be4`. Foram analisados 1.478 DXIL e os 1.478 SPIR-V correspondentes. A captura contém quatro instruções atômicas de 64 bits, uma em cada shader abaixo.

| Identificador no dump | Estágio | Operação DXIL | Destino | Valor anterior |
| --- | --- | --- | --- | --- |
| `07e43d096e42a457` | Compute | `atomicBinOp.i64` selector 7, UMax | `u0, space0`, RWStructuredBuffer stride 8 | Sem referências |
| `0ba12036091e60e2` | Compute | UMax 64 | Mesmo tipo e binding | Sem referências |
| `1cdc3417fdb87b17` | Compute | UMax 64 | Mesmo tipo e binding | Sem referências |
| `a6abd6924b9550dc` | Pixel | UMax 64 | Mesmo tipo e binding | Sem referências |

Os quatro SPIR-V retêm `Int64Atomics` e `OpAtomicUMax` de 64 bits com escopo Device e semântica Relaxed. O mesmo binding lógico em shaders distintos não demonstra que o jogo vinculou a mesma alocação. Os operandos combinam duas palavras de 32 bits. Nesta captura não apareceram CAS, soma, troca ou atomics de 64 bits em groupshared ou imagem. A conclusão cobre somente o trecho capturado de RE9 e não determina o conjunto completo de operações de RE9, PRAGMATA ou Onimusha.

As mensagens do QSA sobre emulação não demonstram que esses SPIR-V específicos chegaram ao driver ou a uma submissão. Seria necessário observar o pipeline efetivamente criado, os resultados das chamadas Vulkan e os lançamentos correspondentes. A captura também não determina se o UMax é a causa das faixas.

## Caminho de implementação na FD725

O primeiro alvo é `UMax` sem retorno usado em UAV estruturado, incluindo estágio gráfico e compute. Dois máximos independentes de 32 bits produziriam um valor incorreto: o máximo de `(2, 0)` e `(1, 0xffffffff)` é `(2, 0)`, mas máximos independentes combinam `(2, 0xffffffff)`.

Uma redução em duas fases só é válida se todas as contribuições puderem ser conservadas ou reproduzidas, a aplicação não observar estado intermediário e os leitores tiverem as barreiras corretas. Uma representação com índice 32 bits e candidatos imutáveis exige controle sobre alocação, publicação, reutilização e todos os acessos por alias. O dump de shaders não fornece esses contratos de recurso. Ainda é preciso mapear os binds, clears, cópias e consumidores no frame, além da duração de cada alocação. Não foi habilitado lowering para os shaders do jogo. A referência ARM64X/ARM64EC permanece pronta para integrar o primeiro lowering validado. Não foi gerado WCP.

## Probe02 autônomo para Winlator

O novo PE x64 é um executável GUI. Contém os mesmos dois SPIR-V já testados, inicia os testes sem argumentos e grava `probe-exp10.txt` na pasta do próprio executável. O programa registra o driver Vulkan e exige o ID Mesa Turnip para despachar. Se o wrapper mascarar a identidade, a recusa fica no log. A escolha do ZIP EXP10 continua sendo feita no gerenciador do contêiner.

Extraia o executável para uma pasta gravável e abra-o diretamente no Winlator com EXP10 selecionada. Envie `probe-exp10.txt`. O build foi verificado como PE x64 com subsistema GUI e import de `vulkan-1.dll`. O núcleo de teste passou no Lavapipe e o binário ainda não foi executado no Winlator.

### Resultado no Winlator Ludashi

O arquivo `probe-exp10.txt` enviado no ZIP confirma `Overall: PASS` pelo executável autônomo. O wrapper identificou Mesa Turnip (driver ID 18), Mesa `27.0.0-devel (git-1c87c60187)`, na Adreno 725 (`0x07030002`). O CAS passou em 32 rodadas de 4.096 invocações e os três casos de soma passaram. O loader reportou `shaderInt64=1`, `shaderBufferInt64Atomics=0` e `shaderSharedInt64Atomics=0`. A identificação confirma o Turnip da revisão esperada. O nome da variante EXP10 depende da seleção no gerenciador, pois o log não inclui o rótulo do ZIP. O resultado valida os dois probes no caminho Wine/Vulkan e não testa o `UMax` de 64 bits do RE9.
