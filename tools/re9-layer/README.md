# Captura Vulkan RE9 Visibility 01

Camada Android ARM64 para registrar os quatro produtores UMax64 e os dois consumidores visCopy conhecidos. Use o Turnip EXP10 e o VKD3D QSA b0d014f já selecionados no Winlator. O ZIP contém o APK assinado, a biblioteca compilada e os scripts. A instalação usa USB e Android Platform Tools no computador. No Windows, rode o bloco ADB manual em PowerShell.

## Instalação e primeira captura

1. Extraia o ZIP no computador. Ative a depuração USB no POCO F5, conecte-o e aceite a autorização. Execute `adb devices` e confirme que o estado é `device`.
2. Execute `adb shell pm list packages winlator`. Anote o pacote da instalação Ludashi, sem o prefixo `package:`. Se a lista vier vazia, abra o Ludashi e consulte a atividade em primeiro plano por `adb shell dumpsys activity activities` (procure `mResumedActivity` ou `topResumedActivity`).
3. No Linux ou macOS, entre na pasta extraída e rode `sh install-layer.sh PACOTE` com o pacote anotado. O script instala a camada, seleciona apenas o Ludashi nas configurações Vulkan e o fecha para que a configuração seja lida no próximo início.
4. Com o Winlator fechado, inicie a captura no computador com `adb logcat -T 1 -v threadtime -s RE9VIS:I GraphicsEnvironment:I VulkanLoader:V vulkan:V "*:S" > re9-vulkan.txt`.
5. Abra o Ludashi no celular e inicie o RE9 com EXP10 e QSA. Reproduza o defeito até o menu ou a primeira cena afetada, feche o jogo, volte ao computador e pressione Ctrl+C. Envie `re9-vulkan.txt`. Uma captura curta reduz o risco de atingir o limite.
6. Procure por `device active`, depois por `module dxil=` e `shader=`. Compare o PID da linha de ativação com `adb shell ps -A` enquanto o jogo ainda estiver aberto se houver dúvida sobre qual processo carregou a camada. Uma linha de um processo de interface, sozinha, não confirma a ativação no jogo.

O método ADB não exige variáveis dentro do Wine. Mantenha as opções do contêiner usadas na captura anterior.

### ADB manual

Salve primeiro os valores atuais dos quatro campos com `adb shell settings get global NOME_DO_CAMPO`. Substitua `PACOTE` nas duas linhas abaixo.

```sh
adb install -r RE9-Visibility-Layer-Android.apk
adb shell settings put global gpu_debug_app PACOTE
adb shell settings put global gpu_debug_layers VK_LAYER_RE9_visibility
adb shell settings put global gpu_debug_layer_app org.re9vis.layer
adb shell settings put global enable_gpu_debug_layers 1
adb shell am force-stop PACOTE
adb logcat -T 1 -v threadtime -s RE9VIS:I GraphicsEnvironment:I VulkanLoader:V vulkan:V "*:S" > re9-vulkan.txt
```

Abra o Ludashi e inicie o jogo enquanto o último comando estiver rodando. Para restaurar depois, use `sh restore-re9-settings.sh` se instalou pelo script. Na instalação manual, execute `adb shell settings put global NOME VALOR` para cada valor anterior e `adb shell settings delete global NOME` para cada valor anterior `null`. Feche e reabra o Ludashi para aplicar a restauração.

### Quando a camada não aparece

O Android pode exigir Ludashi depurável ou opt-in no manifesto. A linha `Vulkan debug layer list` confirma que o Android aplicou a configuração ao app. A linha `device active` no PID do jogo confirma que a camada entrou na cadeia Vulkan usada pelo jogo. Se aparecer somente a primeira, o loader do wrapper pode estar isolado. O libadrenotools upstream carrega uma cópia do loader Vulkan em outro namespace, por isso a confirmação exige a variante exata no aparelho.

Salve também `adb shell dumpsys package PACOTE > re9-winlator-pacote.txt` se a camada não ativar. Envie os dois arquivos para distinguir o filtro do Android de um problema de carregamento pelo wrapper. A biblioteca ARM64 no ZIP pode ser usada numa variante do Ludashi que permita injeção de camadas ou num wrapper preparado para expô-la ao loader. A build exata do APK Ludashi usada nesse aparelho é necessária para ajustar e testar o segundo caminho se o primeiro falhar.

Se houver `device active` no processo certo mas nenhum `module dxil=` ou `shader=`, o filtro de hashes exatos pode estar vendo SPIR-V diferente. Nesse caso, envie a captura curta e os SPIR-V produzidos nessa mesma execução, com `VKD3D_SHADER_DUMP_PATH=./re9-dxil`, para ajustar o filtro.

## Formato e limites

- `module dxil=` registra o identificador DXIL e a impressão FNV-1 do SPIR-V. `shader=` liga o shader ao draw ou dispatch, com o índice de descritor observado em set 2, binding 0.
- `view via=descriptor-set` traz identificador Vulkan do buffer, offset, range, endereço quando consultado e vínculo com memória. `descriptor-bytes-candidate` indica uma hipótese de descritor validada por igualdade dos bytes serializados, sujeita à disponibilidade de mapeamento e à geometria do heap. `unresolved` indica ausência de evidência suficiente.
- `event=fill` usa `a` para o buffer, `x` para o offset e `y` para o valor de preenchimento. Em `copy`, `a/b` são origem/destino e `x/y` são seus offsets. `update` registra offset e tamanho. `record` ordena esses eventos na instrumentação, e `seq` ordena as mensagens emitidas. Algumas linhas são recuperadas do histórico na primeira identificação de um recurso.
- Barreiras de buffers são filtradas pelos recursos rastreados. As barreiras globais e os submits são registrados em command buffers já associados aos shaders. Os submits mostram contagens, sem reconstruir toda a dependência semafórica entre filas. Alterações por CPU em buffers mapeados não são reconstruídas, e há caminhos Vulkan não instrumentados, incluindo descriptor heap nativo e secondary command buffers submetidos por outros buffers.
- Limites por processo: 32 buffers observados, 2.048 eventos de histórico, 2.048 linhas de dados mais aviso de corte e caches limitados a 16.384 entradas cada. A camada não despeja conteúdo de buffers nem módulos do jogo.

Validação local no Lavapipe: carregamento, encaminhamento de chamadas e reconhecimento exato de seis módulos capturados, com um módulo fora da lista usado como controle. APK verificado e biblioteca confirmada como AArch64. Injeção no Ludashi, identificação dos buffers reais e captura em jogo dependem da execução no POCO F5.
