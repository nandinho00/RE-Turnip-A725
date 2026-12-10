# EXP11 Visibility Trace no Winlator Ludashi

A EXP11 é o Turnip EXP10 com instrumentação dentro do driver. A revisão Mesa continua em `1c87c60187064c60a10378fa79e20debf0941f97`, com o patch NIR FP16 e os flushes conservadores de cache para a FD725. O rastreamento não muda as capacidades Vulkan nem a implementação de Atomic64. Mantenha VKD3D QSA b0d014f e as opções atuais do contêiner.

## Captura no POCO F5

1. Importe `RE-Turnip-A725-EXP11-Visibility-Trace.zip` no gerenciador de drivers gráficos do Ludashi, como fez com a EXP10. Selecione **RE-Turnip A725 EXP11 Visibility Trace** para o contêiner do RE9. Feche o contêiner depois da troca e faça uma nova inicialização. Preserve a instalação da EXP10 para voltar a ela depois do teste.
2. Se a configuração de camada externa do teste anterior ainda estiver ativa, restaure-a antes de iniciar o Ludashi. Se usou o instalador da camada, execute `sh restore-re9-settings.sh`. A EXP11 funciona pelo driver importado e não precisa dessa configuração.
3. Conecte o celular via depuração USB e rode no PC, antes de abrir o Ludashi:

   ```sh
   adb logcat -T 1 -v threadtime -s RE9EXP11:I "*:S" > re9-exp11.txt
   ```

4. Abra o RE9. Vá até o menu ou avance até a primeira cena em que conseguir chegar. Feche o jogo, pressione Ctrl+C no terminal e envie `re9-exp11.txt`. A captura é de comandos Vulkan, por isso continua útil com a imagem corrompida. Não é necessário definir variáveis no Wine.

`EXP11 ACTIVE` inclui o PID, o dispositivo e as extensões de descritor habilitadas naquele dispositivo. `module dxil=` identifica os módulos correspondentes quando chegam pela criação de shader module. `shader=` indica draw ou dispatch gravado para um dos seis hashes esperados. Se aparecer apenas `EXP11 ACTIVE`, envie o log assim mesmo. Isso confirma o driver carregado e deixa em aberto se os passes foram atingidos ou os SPIR-V entregues ao Turnip eram diferentes.

## Dados e interpretação

- Filtro exato de quatro produtores UMax64 e dois consumidores visCopy. Os campos `set2`, `slot` e `db_set2` representam o conjunto 2, o índice calculado e a base do binding 0. `view` informa o buffer, tamanho, range, offset, endereço e vínculo com memória Vulkan observáveis pelo driver.
- Na rota de descriptor buffer, a EXP11 usa o offset e o stride do layout nativo do Turnip. Resolve o recurso por igualdade com bytes serializados conhecidos ou, em FD7xx, por decodificação com recodificação e comparação integral. Descritores sem mapeamento de CPU, aliases e descritores não reconhecidos podem ficar sem resolução. É uma amostra na gravação de comandos. Ela não prova o valor de descritores alterados posteriormente pela CPU ou GPU.
- O Turnip desta revisão não anuncia `VK_EXT_descriptor_heap`. O heap D3D12 que QSA traduz para descriptor buffer ou descriptor set é observado nesses caminhos Vulkan. Se um ponto de entrada de heap nativo existir no dispatch, o instrumento registra endereço e tamanho da região, sem tentar deduzir a associação.
- O histórico registra fills, atualizações, cópias e barreiras de buffers. Barreiras globais podem ser recuperadas desde o início do command buffer quando ainda estão no histórico. Submits diretamente associados mostram waits e signals, seus valores, estágios e identificadores. As linhas ordenam gravação ou submissão no CPU, não execução na GPU. Não há reconstrução completa de comandos secundários, clears implementados em shaders alheios ao filtro ou inicialização por stores diretos da CPU.
- Limites por processo de 2.048 linhas mais aviso de corte, 2.048 eventos recentes, 32 buffers observados e 16.384 entradas por cache principal. O rastreamento não despeja imagens ou conteúdo dos buffers.
