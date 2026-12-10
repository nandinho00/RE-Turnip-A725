# Turnip Auto e EXP21

O ZIP recebido contém o HAL Android ARM64 identificado como Mesa
26.0.0-devel git-844d7f8b8f. O ELF tem tabela de símbolos e informações
DWARF. Seu Build ID é 0aec6ab825f421394690d82b3a39c79c15e08285.
O Build ID da EXP21 é d71a2c591d1c248e67cc3e11b19fa743e5456425. A
biblioteca não stripada no diretório de build tem o mesmo Build ID da
EXP21 empacotada e foi usada para comparar símbolos internos.

A árvore do fork PixelyIon para 844d7f8b8f283476bc8fea7c07a40fab708e97f3
foi obtida separadamente. Ela corresponde ao identificador embutido
e confirma as rotinas observadas na desmontagem. Os parâmetros exatos
usados para compilar o ZIP original não estavam no pacote. O Auto
original usa NDK r28 e o build local usa NDK r29.

| Caminho | Diferença verificada |
| --- | --- |
| IR3 | Ambos têm lowering de subgroups e de registradores de 64 bits. A EXP21 tem símbolos de lowering de conversões tipadas e operações de imagem de 64 bits e passa por código novo de otimização de controle FP e acesso non-uniforme. O Auto tem o símbolo de lowering de operações globais de 64 bits da árvore antiga. A existência de um pass no binário não comprova que os shaders do RE9 o executam nem implica suporte nativo a atomics. |
| Cache e autotuner | Ambos têm autotuner. O Auto já registra métricas nas rotinas de tile e render pass. No Banner, emissão de métricas, binning e cálculo da chave da renderização foram reorganizados. O Auto só força o flush amplo via TU_DEBUG=flushall. A EXP21 também o força para o ID alvo no código. O perfil FD725 de ambos inclui o workaround de início de command buffer. |
| Memória | Ambos têm caminhos KGSL para SVM e BOs. Para IOVA solicitada, Auto chama mmap com MAP_SHARED e verifica o endereço retornado. Banner usa MAP_FIXED_NOREPLACE nessa condição e trata EEXIST. O Auto original tem dependência ELF de libcutils.so, ausente na EXP21. A dependência por si só não explica a falha. |
| Submissão | Auto usa kgsl_syncobj_merge retornando a estrutura de syncobj. Na EXP21 a rotina recebe o dispositivo, devolve VkResult e escreve o syncobj validado no parâmetro de saída. O caminho Banner também separa polling de timestamp aposentado da espera bloqueante. |
| Erros de espera | A desmontagem de wait_timestamp_safe no Auto, em 0x9b02c8, mostra retries para EINTR e EAGAIN e retorno 2 (VK_TIMEOUT) para outros erros do ioctl na build fornecida. A EXP21 devolve VK_ERROR_DEVICE_LOST ao receber EDEADLK. Portanto, o relato de gameplay no Auto não permite concluir se o ioctl também falhou naquela sessão. |
| Vulkan | As duas árvores anunciam descriptor buffer e synchronization2. A tabela Turnip consultada não habilita descriptor heap nem mesh shader, mesmo com nomes de mesh no pacote e trampolins genéricos no ELF. Nos dois perfis FD725, shaderInt64 é exposto e shaderBufferInt64Atomics depende de uma propriedade não habilitada para esse perfil. A extensão de atômicos de imagem de 64 bits da EXP21 também é condicionada ao hardware. A lista efetivamente visível pelo QSA continua sujeita ao filtro Android e ao wrapper. |

## EXP22 Auto FP16

A compilação usa uma árvore separada do Auto. Preserva o IR3, autotuner,
política de cache, IOVA e submissão dessa revisão. Aplica o backport
NIR de arredondamento correto para FFMA e FFMA weak em FP16. No caminho
de espera de timestamp, mantém os retries e timeouts reais, propaga
EDEADLK, EPROTO e ENOENT como perda de dispositivo e reporta outros
erros inesperados. Não habilita Atomic64. A correção de FP16 cobre casos
de constant folding. O efeito no RE9 ainda depende do teste no aparelho.

O teste comparativo usa o Auto original e a EXP22 com a mesma ROM,
contêiner e QSA b0d014f. Registre em cada caso se chega ao gameplay e
como aparecem menu, geometria e visibilidade. Se só o Auto original
avançar, ainda será necessário distinguir diferenças de build, correção
FP16 e tratamento da falha de timestamp. A EXP21 fica disponível
como referência Banner. O trabalho de UMax64 fica preservado.

[Árvore PixelyIon no commit do Auto](https://gitlab.freedesktop.org/PixelyIon/mesa/-/tree/844d7f8b8f283476bc8fea7c07a40fab708e97f3)

O build ARM64 e a verificação do ZIP, da ABI ELF e da exportação HAL HMI
passaram no Cloud. O teste local da função de espera com ioctl simulado
cobriu sucesso, retries, timeout e os retornos de erro. A compatibilidade
da build com o Ludashi e o gameplay ainda dependem do POCO F5.
