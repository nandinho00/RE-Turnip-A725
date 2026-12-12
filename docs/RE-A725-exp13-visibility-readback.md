# EXP13 Visibility Readback

A EXP13 preserva a base Mesa Banner e os patches de precisão FP16 e sincronização da EXP10. EXP11 e EXP12 continuam disponíveis. A EXP13 mantém o QSA b0d014f e as capacidades Vulkan da EXP10.

## Por que a EXP12 pode ter perdido os produtores

- O WCP QSA disponível traz DLLs. As strings do binário ARM64 incluem `VKD3D_QSA_EMULATE_64B_ATOMICS`, diagnósticos de ativação por jogo e opções para reutilizar SPIR-V da biblioteca de pipelines. O checkout VKD3D disponível é `91320c7`. Essas evidências confirmam caminhos possíveis e deixam em aberto se o QSA aplicou um lowering específico aos quatro shaders nessa execução.
- O filtro EXP12 dependia do hash dos bytes ou de um store com destino rastreável até o conjunto 2, binding 0. Uma mudança de instruções, um acesso físico ou um índice mais complexo pode perder a associação. Os hashes capturados pertencem ao SPIR-V observado naquela captura. A EXP13 também procura o nome DXIL quando preservado como `OpString` e cataloga candidatos com stores físicos ou atomics de 64 bits. Um store físico no SPIR-V é evidência estática, sem provar que o comando escreveu no intervalo do visCopy.
- Um hit na cache nativa do Turnip, por si só, não evita os wrappers de criação de pipeline. A revisão usada anuncia `VK_EXT_shader_module_identifier` e a referência VKD3D tem caminho de criação por identificador. Uma chamada assim pode dispensar o SPIR-V naquela criação. A EXP13 correlaciona identificadores emitidos no próprio processo e emite `opaque-shader-identifier` para estágios bem-sucedidos sem associação conhecida.
- Os quatro passes também podem não ter sido usados na cena capturada ou ter sido selecionados em outra variante. A EXP12 registrou o consumidor, um preenchimento da alocação com `0xFFFFFFFF` e nenhuma submissão associada ao fill. Isso não determina os dados vistos pelo consumidor.

## Captura A/B no POCO F5

Importe a EXP13 no Ludashi e mantenha VKD3D QSA b0d014f. Faça os dois testes com a mesma configuração e o mesmo trecho do jogo. Use `adb logcat` pelo PC antes de iniciar o RE9. A propriedade é lida ao iniciar o processo. Feche completamente o Ludashi entre execuções.

**A. Leitura com visCopy executando normalmente**

```sh
adb shell setprop debug.re9vis.skip 0
adb logcat -T 1 -v threadtime -s RE9EXP13:I "*:S" > re9-exp13-readback.txt
```

Abra o RE9, alcance o menu ou a primeira cena acessível, aguarde alguns segundos e interrompa o log com Ctrl+C. O marcador deve conter `mode=readback`.

**B. Omitir o visCopy reconhecido**

```sh
adb shell setprop debug.re9vis.skip 1
adb shell getprop debug.re9vis.skip
adb logcat -T 1 -v threadtime -s RE9EXP13:I "*:S" > re9-exp13-skip.txt
```

Repita o trecho. Confirme `mode=skip-viscopy` e `ablation skipped-viscopy`. Se o Android recusar a propriedade, o mesmo modo pode ser configurado com `TU_RE9_VIS_SKIP=1` quando o Ludashi encaminha a variável ao processo nativo. Para voltar à execução normal, retire a variável se usada, rode `adb shell setprop debug.re9vis.skip 0` e reinicie o Ludashi.

Envie os dois logs e diga se a imagem mudou no segundo teste. Esse modo suprime dispatches diretos cujo consumidor e descritor foram reconhecidos. Ele mantém a amostragem de entrada e deixa de atualizar a saída do passe, então pode mudar a imagem ou produzir outros artefatos. Uma mudança liga o sintoma ao passe ou às suas saídas, sem isolar a causa em Atomic64.

## Readback

Antes de um dispatch direto reconhecido em command buffer primário elegível, o Turnip limpa caches e drena trabalhos anteriores, então copia oito janelas de 128 bytes da região resolvida para um BO próprio. Na Adreno 725 com KGSL, a cópia entra no mesmo fluxo do consumidor, com as dependências de submissão do jogo. O driver mantém a referência ao BO de origem e lê o BO de staging depois que a submissão confirma o timestamp aposentado. As consultas são não bloqueantes. O modo padrão mantém o dispatch e nenhum byte do buffer de origem é modificado pela amostragem.

O log informa o pedido, a submissão e o resultado separadamente. `readback` classifica 128 elementos entre zero, todos os bits 1 e outros valores. Outros valores podem ser dados ou lixo e a amostra representa apenas os pontos lidos. São até oito gravações de command buffer por processo, com descarte de amostras cujo resultado pode ter sido sobrescrito antes da leitura. A medição depende de descritores resolvíveis durante a gravação e de o jogo sincronizar outros escritores corretamente. Não suporta command buffers secundários, protected, simultaneous-use ou buffers esparsos. A ausência do resultado não prova que o buffer ficou intocado.

A biblioteca ARM64 foi compilada e empacotada. O teste local do classificador reconheceu os quatro rótulos de produtor com hash alterado e um store físico sintético. O readback e a comparação visual precisam ser executados na Adreno 725.
