# Interceptação Vulkan sem recompilar o Turnip

O QSA pode continuar usando o WineVulkan e a EXP20 original. A tentativa com
camada Android via ADB já mostrou que listar uma camada no loader visível
não confirma que ela entrou na cadeia que cria o dispositivo do jogo. O
código da camada antiga também não acompanha CmdExecuteCommands, então
carregá-la isoladamente ainda deixaria uma das lacunas da captura.

A biblioteca ARM64 do ZIP EXP20 exporta o símbolo HAL Android HMI e não
exporta vk_icdGetInstanceProcAddr. Isso foi verificado na tabela de símbolos
ELF. Uma substituição Linux de ICD via JSON não corresponde a essa ABI.
Um ponto possível de interceptação é o código que abre esse HAL a partir do
ZIP e entrega as funções ao WineVulkan. Dependendo da build, ele pode estar
no wrapper nativo ou na cadeia do loader privado. Um adaptador nesse ponto
pode encaminhar as chamadas ao binário EXP20 existente. Para implementar e
testar o encaminhamento, é necessário localizar esse ponto na build exata
do Ludashi e verificar como ela carrega dependências ARM64 no namespace
privado. O APK Ludashi verificado no aparelho não está no workspace. O APK
existente aqui é o da camada anterior.

## Coleta única para localizar a fronteira

A coleta é somente leitura. Ela copia os APKs instalados e tenta obter
apenas as linhas de mapeamento relevantes dos processos em execução. Em
ROMs que bloqueiam /proc/PID/maps para o usuário shell, a mensagem de erro
é preservada e os APKs ainda podem ser examinados. Não é necessário abrir
o RE9 de novo se o aplicativo já estiver em execução ou se os APKs puderem
ser enviados diretamente. Não é necessário instalar camada ou alterar
propriedades.

Descubra o identificador com `adb shell pm list packages` e execute:

```sh
bash collect-route.sh PACOTE_DO_LUDASHI ludashi-rota
```

Envie os APKs e os arquivos de texto da pasta. Se o Wine ou o wrapper estiver
em um pacote de conteúdo separado, inclua o pacote efetivamente selecionado
no contêiner. O APK por si só pode não conter esse runtime.

## Condição para ativação por ciclo

O gravador existente recebe um lote completo e pode recusá-lo antes de
gravar comandos. Uma interceptação que encaminha cada comando assim que
chega não consegue desfazer o primeiro produtor se descobrir um alias
depois. A ativação exige manter o caminho original até ter um lote validado,
incluindo gerações do recurso, execução de primários e secundários,
estabilidade dos descritores até a execução e sincronização das filas.
Também precisa comprovar o limite de contribuições e o ponto de resolução
antes de cada primeiro leitor. Se uma dessas condições faltar, o lote
original deve ser submetido intacto. Uma propriedade pode habilitar essa
decisão, sem substituir as verificações.

A captura dirigida deve limitar o conteúdo aos binds e operações de memória
que cruzam a região encontrada no visCopy, aos draws com o fragment UMax64,
à expansão dos secundários no ponto de execução e às dependências de
semáforos necessárias para estabelecer a ordem desses acessos. O APK e
o runtime selecionado permitem escolher o ponto em que a camada existente
pode ser estendida para isso.
