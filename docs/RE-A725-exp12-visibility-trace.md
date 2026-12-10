# EXP12 Visibility Trace no Winlator Ludashi

A EXP12 usa o mesmo Mesa Banner, o patch de FP16 e os flushes de cache da EXP10. A EXP11 continua disponível para voltar ao rastreamento por hash exato. Na EXP12, os dois consumidores do RE9 identificam a região de visibilidade a partir do descritor ligado em cada execução. O filtro compara intervalos dentro da mesma alocação Vulkan, inclusive quando a memória foi vinculada a mais de um buffer. O endereço usado no teste anterior não entra no filtro.

## Captura

1. Importe `RE-Turnip-A725-EXP12-Visibility-Trace.zip`, selecione **RE-Turnip A725 EXP12 Visibility Trace** no contêiner e reinicie o contêiner. Mantenha VKD3D QSA b0d014f.
2. No computador, inicie a captura ADB antes de abrir o Ludashi.

   ```sh
   adb logcat -T 1 -v threadtime -s RE9EXP12:I "*:S" > re9-exp12.txt
   ```

3. Abra o RE9 e avance até o menu ou até a primeira cena acessível. Interrompa o log com Ctrl+C e envie `re9-exp12.txt`. O marcador `EXP12 ACTIVE` confirma o driver ativo. O procedimento usa o ZIP e ADB.

## Leitura do log

- `visibility-region` informa a alocação, o endereço, o offset na memória Vulkan e o tamanho da região resolvida pelo consumidor. A região pode variar durante o jogo.
- `writer-candidate` identifica o SPIR-V, pipeline, índice e intervalo de um draw ou dispatch com instruções de escrita para o binding rastreado. Um intervalo sobreposto demonstra associação do descritor, sem provar que uma invocação executou a escrita ou qual elemento foi atingido. O SPIR-V pode ter um hash diferente dos quatro produtores originais.
- `range-event` e `event=` relacionam fills, atualizações, cópias de buffers e barreiras por intervalo. A linha `range-event` mostra memória e offset de cada lado e tem o mesmo `record` da linha `event=`. Eventos recentes anteriores à primeira leitura podem ser recuperados dos históricos de 32.768 operações e 4.096 candidatos.
- `buffer-sync` é uma barreira sobre a região. `sync-summary` reúne, por command buffer rastreado, as barreiras globais com máscaras relevantes de escrita e uso subsequente. `submit-sync` mostra os semáforos das submissões rastreadas. `order` ordena a gravação observada no CPU, sem medir a execução da GPU.
- O orçamento de cada categoria é separado. A captura limita a repetição de candidatos por shader e alocação, reduz as barreiras globais a resumos e mantém cotas próprias para transferências e barreiras de buffer.

A análise de escritores cobre o binding 0 do conjunto 2 quando o SPIR-V aponta para ele via uma cadeia rastreável e usa um índice constante ou derivado diretamente de um dword de push constants. A captura pode deixar de fora escritas por endereço físico, índices dependentes de dados, conteúdo criado ou alterado na GPU e escritas diretas da CPU. Os descritores são observados durante a gravação. Em pipelines gráficos com vários estágios candidatos, o filtro prioriza o fragment shader. As regras e os históricos são limitados por processo.

Os quatro produtores originais foram reconhecidos no teste local do classificador com o hash binário alterado. A execução da EXP12 no POCO F5 permanece por confirmar. A EXP11 confirmou a região consumida, e a inicialização, os escritores reais e a representação usada na execução continuam em investigação. A EXP12 mantém as implementações de Atomic64 e as capacidades Vulkan da EXP10.
