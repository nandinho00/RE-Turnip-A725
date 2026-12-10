# EXP17 QSA Atomic Load Repair

A EXP17 mantém QSA b0d014f, a correção de 14 decorações do módulo a364b03f109a0ac2, os patches da EXP10 e o monitor KGSL e suas mensagens de errno. Selecionar a EXP16 no Ludashi reverte esta versão.

## Evidência do novo módulo

Os 64 fragmentos da EXP16 recompuseram 24.432 bytes e o FNV-1 confere com `9491a5106b7f9d48`. O `OpString` identifica `75815e8c51168802.dxil`. A desmontagem com IDs brutos mostra a única instrução atômica em `0x5d64`: `%1049 = OpAtomicLoad %26 %1048 %63 %50`. `%26` é uint64, `%63` é escopo Device e `%50` vale zero (semântica relaxada). O ID 1049 aparece uma só vez inclusive no fluxo binário de palavras, em sua definição. A instrução não publica uma escrita e pode ser retirada sem perder sincronização ou dados consumidos.

O módulo original falha na validação Vulkan 1.3 por decorações Volatile em IDs que não são declarações de objetos de memória. As 22 decorações no trecho alterado pertencem ao índice não uniforme `%187` e a ponteiros encadeados a partir de `%184`, o acesso à tabela de descritores por esse índice. O reparo do hash exato restaura NonUniform nesses pontos. Remove a leitura relaxada sem uso e a capacidade Int64Atomics que ficou sem instrução correspondente. O resultado de 24.396 bytes passa no spirv-val. O teste local também rejeitou uma alteração de um bit e confirmou que o módulo anterior ainda segue sua própria correção.

O lote KGSL de contexto 19 e timestamp 63594, registrado às 20:31:03.828, continha dois dispatches do shader. Uma espera para o mesmo timestamp retornou EDEADLK às 20:31:05.842. As outras falhas afetaram 63598 e 63602. Outro lote com o shader recebeu 63603. Isso confirma presença em lote afetado, sem identificar a instrução que invalidou o contexto. O log VKD3D contém seis VK_ERROR_DEVICE_LOST. O log Wine registra falha de GStreamer e a desconexão X11, sem ligação direta com o lote. A EXP17 preserva a propagação dos erros.

## Continuidade da redução em dois passes

Este módulo usa o conjunto 2, binding 0, e o DWORD 2 de push constants para selecionar o descritor de visibilidade. A EXP17 estende `producer-uav-binding` para registrar o hash e o intervalo desse produtor separadamente, para verificar se ele participa da primeira faixa, da segunda ou de ambas. O valor 64-bit construído em `%1025` é candidato a operando original do máximo, mas o DXIL 75815e8c51168802 não está no dump anterior, e a instrução capturada já perdeu o operando. Os quatro produtores já adaptados e o resolver com CAS32 permanecem em fonte, sem ativação no driver. O teste ainda precisa determinar a ordem da redução em relação à sobreposição das duas faixas e ao fragment shader.

## Uma execução

Importe o ZIP da EXP17 no Ludashi da ROM 5.10 e mantenha QSA b0d014f. Remova `TU_RE9_VIS_SKIP=1` se configurada, feche o Ludashi e inicie a captura antes de abrir o RE9.

```sh
adb shell setprop debug.re9vis.skip 0
adb logcat -T 1 -v threadtime -s RE9KGSL:I RE9EXP17:I RE9SPV:I "*:S" > re9-exp17.txt
```

Confirme a linha `shader-repaired dxil=75815e8c51168802` com `nonuniform=22`, tente entrar no gameplay e mantenha a captura por 30 a 60 segundos após um eventual travamento. Se o shader aparecer exclusivamente via cache que omite seu módulo, o marcador pode faltar. O ZIP corrige o shader observado e ainda não demonstra correção do congelamento em hardware real.
