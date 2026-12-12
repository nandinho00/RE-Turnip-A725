# EXP15 QSA Shader Repair

A EXP15 aplica uma correção no módulo exato de 15.672 bytes identificado por `a364b03f109a0ac2`, proveniente do DXIL `07e43d096e42a457`. Restaura as 14 decorações `NonUniform` que o QSA trocou indevidamente por `Volatile`, remove o `OpAtomicLoad` relaxado de resultado descartado e a capacidade `Int64Atomics` sem uso. O shader resultante passa no `spirv-val` para Vulkan 1.3. Essa correção mantém a falta de escrita do shader QSA atual. A restauração da contribuição UMax64 é uma alteração separada.

O Turnip aplica a correção em `CreateShaderModule`, no cálculo de identificador a partir de código e no caminho de compute com módulo inline no início do pNext. Um pipeline disponível exclusivamente por identificador antigo pode exigir uma reconstrução do cache de pipelines no aplicativo, se o log não mostrar o marcador. O cache Vulkan do Turnip já inclui o ID do binário do driver. Outros módulos ficam fora da substituição. A seleção do pacote EXP14 reverte a correção. O ZIP preserva a base EXP10, o monitor KGSL, o registro de errno e o readback validado.

## Teste no POCO F5

Importe a EXP15 e mantenha QSA b0d014f na ROM com kernel 5.10. Reinicie o Ludashi. Use o visCopy ativo e comece o log antes do jogo:

```sh
adb shell setprop debug.re9vis.skip 0
adb logcat -T 1 -v threadtime -s RE9KGSL:I RE9EXP15:I RE9SPV:I "*:S" > re9-exp15.txt
```

Retire `TU_RE9_VIS_SKIP=1` se essa variável estiver presente. Confirme `shader-repaired` e tente entrar no gameplay. As linhas `producer-uav-binding` informam o intervalo que o descritor do produtor apontava na gravação, para comparar com `visibility-region`. Se parar, mantenha a captura por três minutos e envie o log. O marcador confirma uma substituição e ainda não demonstra correção do congelamento.

## Integração em dois passes

`tools/exp15/producer_two_pass.py` usa a expressão real do produtor capturado. No ponto original de UMax, publica o par `%633`, com célula `%650`, em uma lista de contribuições com alocação e troca de cabeça atômicas de 32 bits. A variante restaura NonUniform e não declara Int64Atomics. `tools/exp15/visibility_resolve.hlsl` preserva o máximo unsigned dos pares e o valor inicial de cada célula, reutilizando o desenho de `tests/atomic64/visibility_umax.hlsl`. Os dois módulos foram validados com spirv-val. O produtor de contribuição e o resolver ainda não são ativados pelo ZIP.

O contrato do host para ativá-los exige:

1. Associar a scratch ao conjunto 3, binding 0, num pipeline que reserve esse conjunto. Vincular no binding 1 do resolver a faixa exata de saída original, com máximo de células determinado pelo descritor. O mesmo buffer de 128 MiB pode ter regiões parcialmente sobrepostas. A identidade precisa ser por faixa, vida útil e dependências, não pelo endereço bruto ou pelo identificador do buffer.
2. Inicializar contador e flag em zero, configurar quantidade de células e capacidade, e preencher heads com `0xFFFFFFFF` antes dos produtores de cada época. Preservar o valor inicial do destino. O fill anterior da alocação foi com todos os bits 1, mas o primeiro conjunto de janelas da EXP14 realmente lido pelo consumidor estava zerado. Nenhum desses fatos define sozinho o momento de inicialização da saída de cada época.
3. Limitar a capacidade e o total de reservas de cada época para que o contador de 32 bits nunca dê a volta. O custo em bytes é 16 + 4 × células + 12 × capacidade. O flag de overflow impede que o resolver publique um máximo parcial. O resultado antigo permanece no destino e o host precisa tratar a ausência de uma redução completa.
4. Garantir dependência de transferência para produtores, shader write de compute e fragment antes do resolve, e shader write do resolve antes de qualquer leitor. O produtor confirmado chegou por dispatch indireto e pode compartilhar o recurso com os demais produtores. Resolver imediatamente após um dispatch específico deixaria de fora contribuições posteriores. Resolver em todo visCopy poderia combinar épocas diferentes ou violar as dependências de outros consumidores.

O Turnip consegue substituir os bytes do shader do QSA. Integrar o fluxo inteiro por baixo dele exigiria reconstruir a identidade e a ordem dos recursos que o Vulkan observa como descritores de heaps. A integração funcional é mais controlável no VKD3D aberto, que possui os vínculos D3D12, as barreiras, as filas e os pontos de criação de PSO. O build de referência do VKD3D ainda precisa de uma via de inicialização compatível com o jogo sem anunciar uma capacidade geral que ele não implementa. Nenhuma dessas suposições é usada na correção localizada.
