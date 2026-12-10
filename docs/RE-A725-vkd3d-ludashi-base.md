# VKD3D-Proton RE9Base01

Esta base usa VKD3D-Proton 91320c71a02fcd8852d427c73c8e7cd2351cdb14 e o
submódulo dxil-spirv 7ce4a2d2aae92fd4a078c10a59178bafa0668af0.
Inclui o patch já validado para devolver o índice de descritor interno
quando falha a alocação do registro. As DLLs ARM64X vieram do par já
compilado antes da instrumentação. A variante x64 é recompilada em uma
árvore separada, sem a instrumentação. O checkout e o WCP de diagnóstico
anteriores ficam disponíveis.

O QSA b0d014f fornecido tem imagens AMD64 em system32 e i386 em syswow64.
O WCP principal RE9Base01 usa AMD64 em system32 para comparar com a
arquitetura que já rodou RE9 nesse Ludashi. O WCP alternativo contém
ARM64X com visão ARM64EC, para um runtime Wine que carregue essa ABI.
Os perfis direcionam somente os dois arquivos de system32.

## Recompilar

No Cloud, execute a partir da raiz de RE-Turnip-A725:

```sh
bash tools/vkd3d/build_ludashi_base.sh /workspace/vkd3d-proton /tmp/a725-llvm-mingw
```

O script arquiva os fontes nas revisões exatas, percorre os gitlinks
fixados, aplica o patch e compila os dois pares de DLLs. Os binários são
empacotados por `tools/vkd3d/package_ludashi_base.py`, que verifica o
formato PE e os exports e lê de volta o perfil e as DLLs do WCP.

## Estado do teste RE9

Use o WCP x64 em um contêiner de teste com o Turnip EXP22. Guarde o QSA
b0d014f como controle. A EXP21 continua como referência gráfica e os
arquivos Turnip não fazem parte deste build.

A pré-checagem anterior no POCO F5 obteve D3D12CreateDevice com sucesso e
OPTIONS11 com AtomicInt64OnDescriptorHeapResourceSupported igual a zero.
Os relatórios Vulkan da EXP22 também mostram shaderBufferInt64Atomics=0.
Este WCP mantém a lógica de capacidade upstream e não implementa emulação
Atomic64 nem o fallback mesh do QSA. Portanto é uma base testável de carga
e compilação. Gameplay nessa combinação permanece sem validação, e há
evidência de que a checagem inicial vai barrá-lo.

A futura integração do UMax64 pertence ao tradutor DXIL e ao gravador
D3D12. As variantes append e resolver já produzidas servem para conferir
os quatro shaders conhecidos. O host deve carregar o índice da view para
cada produtor, acompanhar o backing do recurso colocado e o escopo dos
aliases, e inserir a resolução antes de validar dependências do primeiro
consumidor. Em ExecuteIndirect ou em listas reutilizadas, bindings e
ordem efetiva precisam ser resolvidos no contexto correto. Implementar
somente UMax de retorno descartado nesses quatro módulos não autoriza
expor suporte geral D3D12 a atomics de 64 bits.

[VKD3D-Proton upstream](https://github.com/HansKristian-Work/vkd3d-proton/tree/91320c71a02fcd8852d427c73c8e7cd2351cdb14)

## RE9Exp01 x64 e formato do importador

O RE9Base01 rejeitado tinha só duas DLLs, sem entradas de diretório e
com tar no formato emitido pelo tarfile. O pacote original QSA contém
sete entradas, com tar GNU, diretórios explícitos, proprietário 0/0,
profile.json e um par de DLLs em cada diretório. O frame Zstandard do
QSA tem janela de 2 MiB, checksum e tamanho de conteúdo não informado.
O x64 RE9Base01 usava janela de 6,66 MiB com tamanho informado. As
diferenças foram corrigidas em conjunto. Sem o erro do importador não
é possível distinguir qual diferença provocou a recusa.

RE9Exp01 preserva o perfil com as quatro associações de arquivo. O par
x64 é compilado do upstream, e o par i386 em syswow64 vem byte por byte
do QSA fornecido para reproduzir o conteúdo esperado pelo Ludashi.
Foram verificados a lista e a ordem dos membros contra o QSA, o frame
Zstandard, as arquiteturas PE e o conteúdo lido de volta. A importação
no Ludashi ainda deve ser verificada no POCO F5.

O override experimental modifica apenas a resposta D3D12 OPTIONS11
quando o processo é re9.exe e o dispositivo é Turnip FD725
(vendor 0x5143, ID 0x07030002, driver ID Mesa Turnip). O opt-out é
VKD3D_RE9_DISABLE_EXPERIMENT=1. Um aviso é emitido quando o override
é utilizado. O controle interno de shaders Atomic64 mantém as
capacidades reais. Assim, o jogo pode passar da consulta OPTIONS11
e ainda receber uma falha ao criar um pipeline que exija Atomic64.
O comportamento foi testado localmente com propriedades e processo
simulados, além de compilado nas DLLs x64.

Importe RE9Exp01 x64 em um contêiner de teste e execute o mesmo trecho
primeiro com EXP22 e depois com EXP21. Use VKD3D_LOG_FILE=./vkd3d.log.txt
se precisar identificar o aviso ou a próxima falha. Separe os resultados
de importação, checagem inicial, criação de pipeline, menu e gameplay.

A integração funcional de UMax64 continua no VKD3D. Este WCP preserva o
rejeitador interno porque ainda não há uma substituição completa do
produtor e do resolver no fluxo de comandos D3D12. Os shaders e
a redução já desenvolvidos são a base dessa etapa.

## Resultado do RE9Exp01 no POCO F5

Nos dois logs o VKD3D registra upstream 3.2.0 e build 91320c71a02fcd8+.
Isso confirma a família de DLL carregada, mas o identificador também é
compartilhado com RE9Base01. O aviso do bypass não aparece. O aviso usa
WARN, acima do nível padrão FIXME, e o comportamento observado não
estabelece sozinho que o caminho de OPTIONS11 foi acionado.

Com EXP21, o primeiro erro Vulkan da captura é `vr -4` na espera de
semáforo timeline, seguido imediatamente por erro na espera de present.
Os erros subsequentes incluem filas de transferência, apresentação e
reset de alocadores com comandos pendentes. O log confirma perda de
dispositivo sem identificar o evento KGSL inicial.

Com EXP22, não há `vr -4` ou erro Vulkan registrado e o usuário chegou
ao gameplay, com menu e cenas sem renderização correta. Há 3.456
registros de IASetVertexBuffers tentando vincular GPU VA sem backing
conhecido. O código só emite a mensagem para BufferLocation não zero
que não resolve no mapa de VA, e então usa binding nulo. A mensagem
não inclui a VA nem o recurso original, e o volume não equivale a
3.456 buffers distintos. Os logs anteriores do QSA não contêm essa
mensagem exata. A diferença é uma pista para investigar a resolução
de VBO, sem atribuir a ela todo o defeito visual ou equipará-la a UMax64.
