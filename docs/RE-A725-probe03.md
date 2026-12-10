# Probe03: máximo de 64 bits por índice atômico

## O que o dump do RE9 mostra

Os quatro produtores do `UMax` usam `RWVisibilityStructuredBuffer`, UAV `u0, space0` com elementos de 8 bytes. O pixel shader e as três variantes compute montam duas palavras de 32 bits e atualizam células usando os mesmos padrões de indexação por blocos de 4×4. O valor anterior não é usado. O pixel shader empacota bits da profundidade na palavra alta e um identificador na baixa. A atualização precisa manter o par de uma mesma contribuição.

Identifiquei dois consumidores estáticos pelo nome e pelo tipo: `visCopy` em `2c1fe6d795f9b713` e `5b63eed4b85f7673`. Ambos leem as duas palavras de `VisibilityStructuredBuffer`, SRV `t0` com elemento `uint64_t`, e escrevem em `RWDepthVisibilityBuffer`. O segundo trata zero como caso especial e compara a palavra alta com a do destino. São candidatos concretos ao consumo do UAV. O dump de shaders não contém o vínculo às alocações, nem clears, cópias ou barreiras de comandos. A inicialização a zero é uma hipótese coerente com o consumidor e ainda precisa de confirmação no trace da execução.

## Implementação validada no Lavapipe

O host publica uma tabela imutável de pares completos de 64 bits, inclusive a célula inicial, antes de enviar o despacho. Cada invocação apresenta um índice. O shader compara o par como unsigned, palavra alta primeiro, e tenta substituir o índice que observou usando CAS de 32 bits. Uma publicação bem-sucedida é o ponto de linearização. O shader publica apenas valores estritamente maiores e uma tentativa perdida implica avanço do máximo. Não há lock dependente de outra invocação. O laço é limitado pelo número de valores no domínio e sinaliza violação se exceder o limite. O host espera uma fence por rodada, com timeout de 30 s, e lê o par vencedor após a barreira de shader para host.

A tabela precisa estar publicada antes de competir e permanecer imutável até o fim. A operação mantém a integridade de um par representado por índice. O jogo usa armazenamento direto de 8 bytes e pode acessá-lo por outras views. O probe não mantém esse contrato do jogo. Integrar a representação exigirá mapear leitores, inicialização/reset, lifetime da tabela de candidatos e as dependências entre os passes. Nenhuma capacidade Vulkan/D3D12 foi alterada.

O HLSL foi compilado para DXIL, traduzido pelo VKD3D de referência e validado para Vulkan 1.3. O SPIR-V requer apenas operações atômicas de 32 bits. Quatro cenários passaram com 32 rodadas e 4.096 invocações por rodada no Lavapipe: metades cruzadas, empate na palavra alta, máximo inicial e valores da faixa de 64 bits. O controle negativo que comparava apenas a palavra baixa falhou no primeiro cenário. Não foi executado no POCO F5 nesta rodada.

## Rodar no POCO F5

### Android ARM64 no Termux

Extraia o ZIP na pasta pessoal executável do Termux. Na pasta extraída, rode:

```sh
chmod +x run-probe03-android
./run-probe03-android indexed-umax-vkd3d.spv umax > probe-umax-termux.txt 2>&1
cat probe-umax-termux.txt
```

### Winlator Ludashi e EXP10

Extraia `Probe03-Winlator-x64.exe` em uma pasta gravável. Com a **EXP10 Cache Sync** selecionada no contêiner, abra o EXE diretamente. O shader está incorporado. O programa só despacha se o loader reportar Mesa Turnip e deixa `probe-umax.txt` ao lado do EXE. Envie os dois logs completos para comparar a identidade dos drivers e os quatro resultados.

A referência ARM64EC continua disponível como base. O lowering do DXIL-SPIR-V e o WCP serão tratados depois da validação no aparelho e da confirmação do contrato de recurso.
