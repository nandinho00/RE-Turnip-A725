# Verificação dos shaders reais

## NIR: resultado local, não execução em GPU
Compilei um teste host separado usando o corpo exato do passe LOCAL4 fornecido, trocando apenas a saída do log Android. Cada SPIR-V privado foi traduzido para NIR com endereçamento explícito de SSBO e validado novamente após o lowering. Não usamos os módulos em duas passagens de WRAP01 para esse resultado.

- 7/7 compute e 1/1 fragment passaram. Cada módulo tinha uma operação de 64 bits antes e zero após. O passe introduziu sete instruções atômicas estáticas de 32 bits e duas barreiras por módulo; elas pertencem a caminhos diferentes e portanto não são sete operações incondicionais por invocação. O retorno estava morto nos oito módulos.
- O controle negativo substituiu UMax por UMin de 64 bits num módulo. SPIR-V válido; no passe LOCAL4 o controle foi rejeitado e continuou contendo uma operação de 64 bits. Isso confirma por execução que o subconjunto exposto não implementa a feature Vulkan geral.
- No IR3 público, essas barreiras SSBO/global em escopo Device são fences de memória. O acquire gera também CCINV em A7xx. Esse resultado vem do caminho de código do backend; o teste host não mediu a execução nem a coerência na FD725.

## Culling e progresso
A cópia reescrita de b677d48c0873c782 validou após três mudanças de operandos. A condição de drenagem e o loop de pendências permanecem. Um caso modelo com raízes já consumidas, pending=1 e os 512 slots vazios pode não avançar: nunca sai token para decrementar pending, e as comparações removidas pelo patch não alteram isso. Não há evidência de que esse estado ocorra no save.

O modelo CPU reproduz ainda dois riscos independentes de atomicidade: duas views do mesmo endereço com chaves de lock diferentes e descarte de um candidato vencedor no limite de tentativas. Esses testes não provam a origem dos congelamentos. Não houve alteração no código de produção ou no kernel; os controles compilados não são distribuídos como correções.
