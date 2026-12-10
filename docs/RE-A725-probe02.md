# Atomic64 Probe02 na Adreno 725

## Executar no Termux

Extraia o ZIP numa pasta executável do Termux, como o diretório pessoal. Em seguida:

```sh
chmod +x run-probe-android
./run-probe-android indexed-cas-vkd3d.spv cas
./run-probe-android split-counter-vkd3d.spv
```

Envie a saída completa. Ela registra o dispositivo selecionado, a versão Vulkan, IDs de fornecedor, dispositivo e driver, nome e informações do driver, versão de conformidade, UUIDs e os bits Atomic64 informados pelo Vulkan. O programa seleciona o primeiro dispositivo listado e cria o dispositivo lógico sem solicitar Atomic64. A identificação vale para o processo Termux. A pilha do Winlator precisa de uma captura própria para confirmar que carrega o mesmo driver.

O usuário confirmou os três PASS do Probe01 no POCO F5 com Adreno 725. Naquela versão, o log identificava a GPU pelo nome, sem identificar completamente o ICD. O Probe02 compilou para Android AArch64 e passou no Lavapipe. A execução deste novo probe na Adreno 725 segue pendente.

## Contrato e resultado esperado

O CAS usa um domínio conhecido e imutável de valores: palavra baixa `0x5a5aa5a5` e palavra alta `0xcafebabe XOR índice`. O estado armazenado é somente o índice de 32 bits. O CAS nativo de 32 bits sobre o índice é o ponto de linearização e seu valor de retorno é decodificado para as duas palavras anteriores. O teste executa 32 rodadas com 4.096 invocações contendentes. Verifica um único vencedor, o valor original retornado ao vencedor, o valor vencedor retornado às outras invocações e a falha de comparação quando apenas a palavra alta difere. O acesso host é sincronizado após a conclusão do despacho.

O layout é específico do probe. Não pode substituir uma palavra D3D12 de 64 bits de domínio arbitrário, cargas ou stores diretos que a alcancem por aliases, nem estabelecer por si só o ordenamento de outros recursos. O SPIR-V contém CAS de 32 bits, com escopo QueueFamily e sem capacidades Int64. O teste valida a operação sobre a célula representada. Publicação entre filas, sincronização de memória externa e outros tipos de recursos requerem testes próprios.

## Capturar e classificar os shaders do jogo

Os logs fornecidos contêm checagem de capacidade, mensagens de compatibilidade e a emulação anunciada pelo QSA. Nenhum traz bytecode ou instruções DXIL do RE Engine. No Winlator, crie uma pasta gravável que o processo Windows consiga acessar e defina `VKD3D_SHADER_DUMP_PATH` para o caminho dessa pasta dentro do contêiner. O WCP inclui esse nome de variável, e o upstream usa o controle para gravar `.dxil` e `.spv`. A gravação pelo fork precisa ser confirmada no aparelho. Inicie o jogo, reproduza até o menu e reúna os DXIL dessa execução. Se não houver dump, registre isso antes de mudar de driver.

```sh
python3 inventory_dxil.py --dxc /caminho/dxc /caminho/dumps/*.dxil
```

A ferramenta registra SHA-256, tipo da operação, forma por handle ou ponteiro e se o resultado SSA é referenciado. Validada com amostras DXC de CAS e soma de 64 bits em UAV e groupshared, e com o probe sem operações nativas de 64 bits. Ela não prova liveness, não resolve aliases ou acesso bindless e não afirma que todas as instruções estáticas foram executadas. O próximo passo de tradução depende dessas capturas e de um caso mínimo que preserve tipo de recurso, acessos concorrentes e sincronização.

## Preparação para Winlator ARM64EC

O teste de shaders usa a API de tradução do VKD3D upstream no host e é independente da arquitetura da DLL. O runner do pacote é um ELF Android AArch64. O perfil WCP original do usuário mapeia DLLs x86-64 para system32 e DLLs x86 para syswow64. Para uma build própria, o checkout upstream identificado nas notas de integração fornece `build-arm64x.txt` e exige a toolchain correspondente. A toolchain ARM64EC não está instalada neste ambiente.

Antes de gerar um WCP, valide as DLLs PE e seus exports com uma ferramenta que reconheça ARM64EC/ARM64X, verifique o mapeamento esperado na versão do Winlator utilizada e confirme por log que o Wine carregou a DLL pretendida. A validação de uma DLL futura deve incluir o probe e o comportamento nativo da FD735 quando disponível. Nenhuma capacidade nem configuração do WCP foi alterada nesta etapa.
