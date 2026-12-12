# EXP24 Rendering Fix

A EXP22 e a EXP23 chegaram ao gameplay no POCO F5 com QSA b0d014f, com
pausas recuperáveis segundo o teste no aparelho. O vídeo de 23,7 segundos
mostra a câmera em movimento, personagens em silhueta e geometria parcial
do cenário. Os dois logs incluem mensagens de fallback do gralloc, mas
nenhum registro literal de EDEADLK, VK_ERROR_DEVICE_LOST ou falha de
timestamp. Esses binários não têm os contadores RE9KGSL, portanto a
ausência desses registros não esclarece a causa das pausas. Os logs
também não confirmam que o shader reparado da EXP23 foi recompilado.

## Diferenças relevantes

| Build | Compilação e renderização |
| --- | --- |
| EXP20 | Mesa 27 Banner, correção FFMA FP16, flush amplo da EXP10 para FD725 e sincronização nativa do Banner. Possui reparo QSA por modo opcional e instrumentação que pode inserir readbacks. |
| EXP21 | Mesma base e correções gráficas da EXP20. Desliga os hooks de captura e reparo por padrão. A falha KGSL persistiu com trace=off. |
| EXP22 | Mesa 26 Auto, com backports de FFMA FP16 e propagação de erros de espera KGSL. Mantém as políticas de cache e renderização do Auto. |
| EXP23 | Acrescenta à EXP22 apenas a restauração das 14 decorações NonUniform do módulo compute a364b03f109a0ac2 quando seus bytes estão disponíveis e correspondem à assinatura. Mantém o AtomicLoad do QSA, portanto não implementa a contribuição UMax64 perdida. |
| EXP24 | Mantém a EXP23 e acrescenta a espera de registradores do blit 3D GMEM para FD725. |

Cenas que renderizaram na base Banner justificam comparar alterações de
renderização dessa base. Os resultados anteriores não isolam qual delas
explica a imagem nem associam a ausência de toda a geometria ao UMax64.

## Alteração selecionada

O Auto salva o estado do render backend em scratch com CP_REG_TO_SCRATCH
em store_3d_blit. No hardware sem espera implícita, a leitura pode observar
o estado anterior e o blit pode acabar restaurando esse estado obsoleto.
O commit Banner 1c87c60187 ordena a leitura com WFI. A EXP24 porta
apenas essa proteção para o caminho GMEM 3D da FD725, mantendo a espera
já existente do Auto para invalidar cache antes do draw. Não aplica o
flush global da EXP10, não altera UBWC nem sysmem e não muda a
submissão KGSL. Não há evidência de que a cena capturada entre nesse
caminho específico. O teste no POCO F5 dirá se ele altera a imagem.

As referências EXP22 e EXP23 estão em turnip_workdir/reference-exp22 e
turnip_workdir/reference-exp23, respectivamente. As capturas SPIR-V
e a implementação de UMax64 em dois passes seguem disponíveis. O contrato
de inicialização e reutilização das regiões sobrepostas ainda bloqueia sua
ativação no jogo. Não houve nova interceptação do wrapper neste teste.

Para testar, importe EXP24 com o mesmo QSA e contêiner. Compare com EXP23
na rua mostrada no vídeo, observando se a mesma cena ainda entra em
gameplay, se superfícies e personagens voltam a ter cor e se as pausas
continuam recuperáveis. O pacote não requer propriedades ADB.
