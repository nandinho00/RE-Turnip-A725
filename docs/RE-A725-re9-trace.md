# RE9Vis01: diagnóstico Vulkan/D3D12 para RE9

Base upstream `91320c71a02fcd8852d427c73c8e7cd2351cdb14`, toolchain LLVM-MinGW UCRT 20261202 e alvo ARM64X com visão ARM64EC. Este pacote substitui só as DLLs de system32 no perfil WCP. Use um contêiner de teste e guarde o WCP QSA original para restaurá-lo.

## Testar a checagem antes do jogo

1. Mantenha Turnip EXP10 e use um contêiner Wine ARM64EC compatível com DLLs ARM64X. Importe e selecione `VKD3D-RE9Vis01-ARM64X.wcp`. Reinicie o contêiner.
2. Extraia `Check-RE9-Options11-x64.exe` numa pasta gravável e execute-o no mesmo contêiner. O resultado fica em `re9-options11.txt` ao lado do EXE. Ele carrega `d3d12.dll` pelo Wine, tenta criar o dispositivo padrão e consulta `D3D12_OPTIONS11`. Esse arquivo é uma pré-checagem, e não executa o jogo.
3. A EXP10 observada reporta `shaderBufferInt64Atomics=0`. O upstream calcula OPTIONS11 como esse bit **e** alinhamento menor ou igual a 16, logo espera-se valor falso no mesmo dispositivo. O teste no POCO F5 precisa confirmar se a DLL é carregada. Quando o valor for falso, restaure o QSA para capturar. Nenhuma capacidade foi modificada.

Se o jogo passar pelo gate com esse pacote, acrescente ao atalho `VKD3D_RE9_TRACE_FILE=./re9-visibility.txt` e mantenha `VKD3D_LOG_FILE=./vkd3d.log.txt`. Inicie até o menu. O caminho relativo é resolvido pelo processo Wine e precisa apontar a um diretório gravável. Envie `re9-visibility.txt`, `re9-options11.txt` e o log do jogo.

## Conteúdo e limites

O tracer identifica os seis hashes DXIL já verificados, filtra os usos por pipeline e resolve u0 ou t0, space 0 em tabelas com metadados de buffer ou em root descriptors raw VA. Emite slot, faixa de bytes da view, base/tamanho do backing quando resolvido, offset, cookie e list/command buffer. Faixa zero ou slot UINT64_MAX exigem atenção: o segundo também indica que a busca não usou uma tabela. O tamanho de root descriptor é inferido até o fim do backing e não é o tamanho de uma view criada por D3D12. Os registros são snapshots na gravação. Atualizações de descritores após gravar, aliases que reutilizam VA e recursos de ExecuteIndirect que reescreve bindings requerem confirmação adicional.

Criação, cópias, clears, barreiras legadas ou buffer/global enhanced entram num histórico circular de 4.096 eventos. Após identificar um buffer, o diagnóstico recupera eventos anteriores sobrepostos e grava operações novas relacionadas. Os valores de clear aparecem em `args` (quatro palavras hexadecimais). Para cópia, `args` contém offset de destino, offset de origem e tamanho. Para criação, estado inicial, flags do heap, offset no heap e tipo do heap. Para transição legada, estado anterior, novo estado, flags e subresource. Para barreira enhanced, scopes de sincronização e máscaras de acesso. O tracer registra submissões de listas marcadas e sinais/esperas nas filas observadas a partir da primeira submissão relevante.

O limite total é 4.096 linhas, além de cabeçalho e registros de capacidades. A ordem de gravação não é a ordem de execução da GPU. A janela pode perder eventos antigos, e subir os limites não resolve a falta de visibilidade de writes da CPU, descriptors sem metadados, comandos que o trace não observa ou reuso de listas. O tracer não copia conteúdo do recurso. Está previsto para uma execução curta e não foi validado com o RE9 no aparelho.

## Captura sem substituir o QSA

O QSA fornecido é binário sem fonte. O patch upstream não pode ser reaplicado nessas DLLs. A alternativa compatível é uma captura Vulkan **abaixo do QSA**, via uma camada de captura Android que realmente intercepte o processo gráfico do Winlator. Reserve a captura para um frame com os seis pipelines. Se a sessão já tiver uma camada RenderDoc funcional, a DLL QSA contém o nome `ENABLE_VULKAN_RENDERDOC_CAPTURE`. Defina `ENABLE_VULKAN_RENDERDOC_CAPTURE=1` no perfil para sinalizar a captura ao VKD3D. A variável sozinha não instala uma camada nem captura um frame, e seu efeito exato no fork não foi validado.

Na captura Vulkan, correlacione os módulos com os SPIR-V do dump e siga os buffers/offsets do produtor ao `visCopy`, incluindo clear/copy, memory dependencies, eventos e submissões. Uma captura em outro dispositivo (por exemplo RADV em um PC) pode servir de referência se carregar os mesmos shaders e o mesmo layout. Registre a plataforma e não use a referência como prova de identidade das alocações no Winlator.

A EXP10 está preservada. Nenhum hook em DLL QSA, alteração de capacidade ou lowering de UMax foi feito neste diagnóstico.

## Resultado da pré-checagem no POCO F5

O arquivo enviado pelo usuário registra `D3D12CreateDevice=00000000` e `CheckFeatureSupport(OPTIONS11)=00000000`, com `AtomicInt64OnDescriptorHeapResourceSupported=0`. A criação de dispositivo e a consulta tiveram sucesso. O caminho `C:\windows\system32\d3d12.dll` identifica o módulo consultado pelo verificador, mas não distingue o pacote instalado ou o `d3d12core.dll` efetivamente carregado. O teste confirma que essa execução não expõe a capacidade requerida. Nenhum draw ou dispatch do RE9 foi capturado por esse verificador.
