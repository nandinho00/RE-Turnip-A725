# Captura do ciclo de visibilidade no POCO F5

O ZIP EXP20 Visibility Contract Capture é uma variante da EXP20 para coletar
uma execução com QSA b0d014f. A propriedade ativa os registros no caminho de
submissão KGSL. Os shaders e comandos continuam com o comportamento da EXP20.

O vínculo que falta para a EXP21 é a sequência efetivamente submetida para a
mesma geração de alocação. É preciso identificar quem inicializa a união,
quais pipelines compute e fragment escrevem ali, qual dependência precede o
primeiro visCopy e em que ponto CubemapFilterCS reutiliza a região. Os logs
da EXP20 registram candidatos na gravação. Essa ordem pode divergir da ordem
de submissão e o mesmo command buffer pode ser reaproveitado.

## Um teste

Importe o ZIP no Winlator Ludashi e selecione **RE-Turnip A725 EXP20 Visibility
Contract Capture** com QSA b0d014f. Com o Ludashi fechado, execute no PC:

```sh
adb shell setprop debug.re9vis.contract 1
adb shell setprop debug.re9vis.shader off
adb shell setprop debug.re9vis.skip 0
adb shell setprop debug.re9vis.indirect off
adb logcat -T 1 -v threadtime -s RE9CONTRACT:I RE9EXP20:I RE9KGSL:I "*:S" > re9-contract.txt
```

Abra o RE9, faça uma tentativa de entrar no gameplay e capture até entrar nele
ou até 120 segundos após a aparente parada. Encerre o log com Ctrl+C e anexe
`re9-contract.txt`. Para desativar, feche o Ludashi e execute
`adb shell setprop debug.re9vis.contract 0`.

O marcador esperado é `capture=active umax=off`. Cada linha usa
`src/dst=geração_da_alocação:offset:tamanho`. Ordene por submissão e índice
do command buffer, e depois pela ordem dos comandos dentro dele. O timestamp
KGSL identifica a submissão ao correlacionar com `RE9KGSL`. Em filas
diferentes é preciso estabelecer a dependência por semáforo. O campo
`rendering` informa o estado de renderização nos eventos de shader.
Há no máximo 768 linhas de eventos, das quais até 160 são barreiras.

A captura cobre as operações e os descritores já reconhecidos pela EXP20.
Aliases por endereços físicos não resolvidos, operações não interceptadas,
trabalho em command buffers secundários e inicializações submetidas antes
de a região ser descoberta ainda podem ficar fora. `overflow=1` e
`budget-exhausted` evidenciam perda por limite. A falta de uma linha de
escrita não demonstra ausência de uma escrita. A captura, por si só, não
autoriza ativar o gravador em um lote com esse tipo de lacuna. Os readbacks
existentes continuam disponíveis nos logs da EXP20.

## Resultado da captura no POCO F5

O log atingiu 768 eventos, todos no contexto 21. Foram 24 compute-uav, 329
compute-writer, 204 viscopy, 51 graphics-writer e 160 barreiras globais.
O limite foi atingido às 04:26:56.568, antes dos EDEADLK às 04:27:44.555.
O monitor KGSL continuou registrando a drenagem até 150 segundos sem progresso.
Os oito readbacks controlados somaram 1.024 zeros. O primeiro, no timestamp
21522, corresponde à amostra de ordem 193722.

### Onde a resolução poderia entrar

No timestamp 21522, submissão 31199, geração 30475 e índice 1, há dois
grupos produtor → barreira → dois leitores no mesmo command buffer.
As ordens são 193716–193720 e 193798–193802. Os quatro leitores e ambos
os bindings do produtor apontam para a geração 43 e o intervalo
[524288, 7897088). As barreiras incluem compute, fragment e pré-rasterização,
com acessos shader read/write na origem e shader read no destino. A
resolução teria de terminar antes das ordens 193718 e 193800. Uma única
resolução depois do segundo produtor chegaria tarde para os dois primeiros
leitores. A barreira existente pode ajudar a localizar a fronteira, mas o
resolver precisa de dependências para escrever a saída e publicar essa
escrita aos leitores.

O registro histórico 89 é um fill com padrão 0xFFFFFFFF que cobre o buffer
inteiro de 128 MiB. Está associado a outro command buffer, sem timestamp
de submissão no log. A linha aparece novamente por correlação retrospectiva.
Ela não estabelece o valor inicial nem a última escrita da região antes
de nenhum dos dois grupos. Os readbacks amostrados não demonstram esse
estado inicial. O filtro de cubemap volta a aparecer no mesmo VkDeviceMemory
perto da falha, depois que a cota de captura termina, portanto não estabelece
o início ou fim da reutilização em relação aos grupos candidatos.

### Overflow e shader gráfico

Os 12 registros com overflow pertencem todos ao mesmo command buffer,
geração 30478, submetido em 21530 na submissão 31207. O sinalizador é por
command buffer e indica que o diário atingiu 256 eventos ou que pelo menos
o registro mais antigo saiu do anel compartilhado. O formato não distingue
as duas causas. Não é overflow de contribuições do UMax64. As 12 linhas
são acessos candidatos de 63df409545bb12a9 em [2621440, 19398656), um
intervalo que cruza a visibilidade. Nenhuma linha em 21522 tem overflow.
Como 21530 foi submetido depois, ele não trunca os dois grupos de 21522.
A atribuição do restante do ciclo à mesma região continua incompleta.

O FNV-1 do SPIR-V de f2f4dc843297e510 coincide exatamente com
a0fa9c9f73720147. O DXIL identifica o entry point drawMaterialID.
A desmontagem mostra OpAtomicOr e OpAtomicIAdd de 32 bits, sem UMax64.
O binding rastreado [2686976, 3101696) cruza a visibilidade. Sua primeira
submissão registrada é 21524, após 21522, mesmo com ordem de gravação
193234. Logo, classificar esse draw pela ordem de gravação introduziria
um falso produtor fragment no primeiro grupo. Também há escritores
compute de outras vistas submetidos em 21526 e 21530.

### Condições para ativar

O código existente e o arquivo de shaders permitem verificar o ponto de
inserção, as operações estáticas de cada módulo que tem correspondência,
o significado de overflow e as barreiras que o gravador precisa emitir.
Para ativar o lote real ainda é preciso estabelecer a última inicialização
ou escrita anterior, a cobertura dos produtores com seus bindings reais,
a ausência ou ordenação dos aliases durante cada grupo e um limite
conservador de contribuições. A captura não permite recuperar
retroativamente operações descartadas ou nunca interceptadas. Esses dados
precisam vir de uma gravação de API que preserve o estado dos descritores e
a execução de secundários, ou de um adaptador funcional que consiga
demonstrar essas condições antes de alterar os comandos. O shader fragment
UMax64 ainda não foi vinculado a nenhum draw do ciclo candidato. A EXP21
funcional permanece sem ativação.
