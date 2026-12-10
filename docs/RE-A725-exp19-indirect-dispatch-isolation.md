# EXP19 Indirect Dispatch Isolation

Preserva EXP18 no modo de shader off, a correção anterior de a364b03f109a0ac2, QSA b0d014f e o tratamento de perda de dispositivo. Os modos opcionais de shader da EXP18 permanecem disponíveis. A EXP19 acrescenta captura de argumentos em GPU, desmontagem da variante IR3 e uma ablação exata de dispatch indireto.

## O que a EXP18 OFF mostrou

- O primeiro compute entrou com o SPIR-V reparado e `instrlen=1`. O segundo módulo `9491a5106b7f9d48` entrou byte a byte original por um VkShaderModule, teve miss no cache e completou o caminho IR3 com `instrlen=3`.
- Os zeros dos contadores anteriores não bastam para provar DCE. `get_deref_nir_atomic_op` traduz o `OpAtomicLoad` de SSBO para `nir_intrinsic_load_deref` com `ACCESS_ATOMIC`; o contador anterior cobria `load_ssbo` e atomics RMW. `tu_spirv_to_nir` chama `nir_opt_dce` antes de retornar. O resultado SPIR-V da leitura é descartado, o escopo é Device e a semântica é relaxada. O único outro store no módulo são três stores Workgroup, sem saída persistente. Isso torna a eliminação do shader principal plausível. A EXP19 mede também `load_deref` com `ACCESS_ATOMIC` após a tradução e desmonta os bytes de `v->bin` da variante selecionada.
- O módulo foi gravado em command buffers de timestamps 51733 e 51742. O contexto consumia 51733 e havia aposentado 51732 no período da falha. O ioctl devolveu 8 linhas de EDEADLK nos alvos 51733, 51740 e 51741; a métrica interna de waits mostrou quatro erros e o QSA imprimiu seis DEVICE_LOST. A invalidação pode avançar os marcadores do contexto sem completar o trabalho pendente.
- O registro de buffer provou que os 12 bytes a partir de offset 397328 caíam dentro de 128 MiB. A GPU A7xx recebe o endereço desses três dwords em `CP_EXEC_CS_INDIRECT`. O log não mostrou X/Y/Z nem quem os escreveu. VKD3D aberto emite, em seu caminho de patch de indiretos, dependência de compute shader write para draw indirect/indirect command read. O perfil fechado QSA registra `indirect_sync=off` e `barrier_elide=on`; esse texto não prova quais dependências foram emitidas naquela chamada.
- O KGSL de referência exige `KGSL_CONTEXT_FAULT_INFO` para o relatório de contexto invalidado. Na captura, a consulta respondeu EINVAL e não houve marcador `fault-info enabled=1`. A opção já disponível na EXP18 pode ser ativada na nova captura, sem alteração do retorno de DEVICE_LOST.

## Uma comparação focada

Em ambas as execuções use a ROM 5.10, QSA b0d014f, mesmo shader mode `off` e visCopy ativo. Retire `TU_RE9_VIS_SKIP=1` se estiver definida. Encerre completamente o Ludashi entre execuções e ajuste propriedades antes de abri-lo.

Primeiro, capture com o dispatch executando:

```sh
adb shell setprop debug.re9vis.shader off
adb shell setprop debug.re9vis.skip 0
adb shell setprop debug.re9vis.fault 1
adb shell setprop debug.re9vis.indirect sample
adb logcat -T 1 -v threadtime -s RE9KGSL:V RE9EXP19:V RE9IR3:I RE9SPV:I "*:S" > re9-exp19-sample.txt
```

Se ainda travar, tente a mesma seção com `adb shell setprop debug.re9vis.indirect skip` e arquivo `re9-exp19-skip.txt`. O modo skip omite apenas `vkCmdDispatchIndirect` do módulo exato, em command buffers primários elegíveis na FD725. Ambos os modos usam o mesmo caminho de amostragem e sincronização quando elegíveis. Registre 30 a 60 s após o travamento. Se `sample` entrar no gameplay, envie esse resultado antes de usar skip: a sincronização adicional já pode ter influenciado o sintoma.

O readback copia X/Y/Z imediatamente antes do dispatch para uma staging privada, usando canários e marcador de controle. A amostra é elegível só se o marcador passou e os dwords mudaram. Há até oito amostras deste tipo, reservadas separadamente das de visibilidade. O monitor também tenta recolher dados quando não chegam novos submits. `within_limits` verifica 65535 por dimensão, sem afirmar que os valores são os pretendidos pelo jogo. Um contexto invalidado pode nunca ter executado a cópia e nesse caso o controle deve falhar.

`indirect-transfer` cobre apenas transferências recentes para a janela de argumentos. Ausência de registro não exclui produtor compute. A cópia acrescenta espera e limpeza de cache, portanto alterar o sintoma no modo sample também é evidência sobre ordem/sincronização. A ablação não reporta sucesso falso para qualquer erro KGSL. `fault-info` confirma flag solicitada ao contexto, e `fault-page` depende do kernel preencher o relatório. Se `adb shell dmesg` for permitido pela ROM, o trecho KGSL/IOMMU do mesmo teste pode complementar o relatório.

## UMax64 em duas etapas

O gerador agora aceita `--shared-range`. Quatro produtores originais e a variante QSA recuperada passaram em spirv-val com um binding readonly que aplica o deslocamento de célula por faixa e valida os limites da vista e da lista canônica. Isso permite combinar as faixas sobrepostas sem resolver o mesmo endereço duas vezes. A integração precisa determinar a época compartilhada, incluir os escritores fragment e compute e inserir a resolução em suas dependências. Continua desativada no ZIP.

O ZIP ARM64 foi compilado e verificado. A desmontagem e o readback reais precisam do teste no POCO F5. As EXP16 e EXP18 continuam preservadas.
