# EXP14 KGSL Progress

Build diagnóstica Android ARM64 para Adreno 725. Parte da EXP13, preserva o Mesa Banner e os patches de precisão FP16 e cache da EXP10. Os pacotes anteriores permanecem disponíveis. Use a ROM com kernel 5.10 e VKD3D QSA b0d014f.

## Captura

Importe o ZIP e selecione **RE-Turnip A725 EXP14 KGSL Progress** no Ludashi. Feche o Ludashi completamente entre trocas de driver. Retire `TU_RE9_VIS_SKIP=1` se usou essa variável na EXP13. No computador, antes de abrir o jogo:

```sh
adb shell setprop debug.re9vis.skip 0
adb logcat -T 1 -v threadtime -s RE9KGSL:I RE9EXP14:I RE9SPV:I "*:S" > re9-exp14.txt
```

Abra o RE9 e tente entrar no gameplay. Se a tela parecer parada, capture mais **3 minutos a partir desse momento**. Se entrar em gameplay, capture mais **30 segundos**. Pressione Ctrl+C e envie `re9-exp14.txt`. O log precisa começar antes de abrir o jogo, pois o SPIR-V selecionado sai uma vez por variante. Basta uma execução com o visCopy ativo.

## Como interpretar

- `RE9KGSL` registra progresso por contexto a cada 5 s enquanto há trabalho ou uma submissão em andamento e a cada 15 s quando a fila está drenada. A leitura dos timestamps é a cada segundo e independe das cotas dos shaders. `entered/returned` conta chamadas da rotina KGSL, `gpu_submits` conta rotinas que publicaram um timestamp e `pending_ts` é uma distância na sequência modular de timestamps, sem equivalência garantida a quantidade exata de submissions.
- `gpu-pending` com `consumed` ou `retired` avançando indica progresso. `gpu-no-progress` significa pelo menos 15 s de trabalho KGSL pendente sem avanço observado. Pode incluir uma dependência externa sem sinal. `submit-no-return` indica chamada sem retorno com a fila observada drenada. `queue-drained` sem novas entradas desloca a investigação para o jogo, o wrapper e esperas do runtime acima do KGSL. Nenhum desses estados isoladamente prova um hang de hardware.
- `submit_fail`, `submit_errno`, `wait_timeout`, `wait_error` e `reset` mostram erros observados pelo caminho nativo. Polls de timeout zero são excluídos da contagem de esperas expiradas. `reset` reflete consultas já feitas pelo driver, porque consultar a propriedade adicionalmente consumiria o status pendente.
- O readback preenche as 128 posições do staging com canários distintos de zero e acrescenta uma cópia GPU de controle no mesmo BO. `control=pass` exige que o marcador chegue e que todos os canários sejam substituídos. `readback-invalid` descarta o resultado. O buffer do jogo serve apenas de origem.
- `RE9SPV` registra o corpo de até duas variantes do produtor identificado pelo hash `a364b03f109a0ac2` ou pelo rótulo DXIL `07e43d096e42a457`. `write-slot` mostra índices estaticamente reconhecidos para set 2, binding 0. O corpo exato permite seguir outras rotas de escrita e verificar a tradução. A EXP13 identificou o rótulo e o dispatch, mas os 1.478 arquivos anteriores não incluem o corpo com esse hash. A ausência de Atomic64 observada no log não basta para inferir o algoritmo que o QSA usou.

No workspace, extraia o corpo verificado com:

```sh
python3 tools/exp14/reassemble.py re9-exp14.txt a364b03f109a0ac2.spv
spirv-dis a364b03f109a0ac2.spv -o a364b03f109a0ac2.spvasm
```

A EXP14 é de diagnóstico. As capacidades Vulkan e a execução de UMax64 permanecem como na base. O comportamento do monitor e o readback no POCO F5 ainda requerem o primeiro teste com esse ZIP.
