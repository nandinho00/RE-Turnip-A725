# EXP18 QSA Isolated Modes

## Comparação da EXP16 com a EXP17

A EXP17 manteve a correção de 14 decorações para `a364b03f109a0ac2`. O comportamento novo foi substituir o segundo módulo, `9491a5106b7f9d48`, com 22 alterações de NonUniform e a remoção da leitura atômica de 64 bits sem uso e da capability correspondente. A EXP17 também passou a registrar o descritor do segundo produtor e ganhou um novo identificador de cache do binário. A cena escura reapareceu na EXP17, mas a combinação das duas mudanças no segundo shader impede atribuir a regressão a uma delas.

Em `CreateShaderModule` e `GetShaderModuleCreateInfoIdentifierEXT`, o wrapper da EXP17 entrega a versão alterada à implementação Vulkan e separadamente chama `target` sobre os bytes originais. `producer-signature` lê essa análise original. Por isso `atomic64=1` continuou aparecendo. O log `shader-repaired` podia sair no caminho que só calcula identificador. As duas linhas, mesmo juntas, não comprovam a compilação daquela variante em NIR ou IR3.

Mesa copia os bytes efetivos para `vk_shader_module` e usa o BLAKE3 do código no hash da etapa. O helper de identificador a partir do create-info usa os bytes efetivos, assim como a criação do módulo. Um estágio inline no início de pNext é reescrito no wrapper de compute. Um módulo inline precedido por outra estrutura pode passar pelo backend intacto. Cache com identificador puro pode selecionar um executável sem SPIR-V naquele ponto.

A EXP18 imprime `original_atomic64` no rastro do produtor, e `pipeline-input` no backend compute com hashes original/efetivo, presença de Atomic64 no SPIR-V efetivo e indicação de módulo, inline ou identificador correlacionado. Em miss, registra `nir` e `ir3-selected compiled=1`; em hit, `ir3-selected compiled=0`. Identificadores desconhecidos continuam marcados como opacos no trace. O modo participa do UUID do cache, impedindo reutilização silenciosa de objetos persistentes entre modos nesta versão. A auditoria em hardware ainda precisa confirmar o caminho usado na execução real.

## KGSL e dispatch indireto

Na EXP17, `suspect-submit` associa o módulo suspeito ao contexto 4 e timestamp 61403. O ioctl de espera retornou EDEADLK para esse timestamp cerca de dois segundos depois. A fila observada parou de receber trabalho por 181 s. Os anexos não contêm endereço de page fault ou pacote CP identificado. A coincidência do lote não identifica se a falha veio do shader, de um acesso a outro recurso ou de argumentos produzidos na GPU. Os logs Wine também contêm quatro timeouts de seção crítica de 60 s.

A EXP18 registra o buffer, endereço base, offset, tamanho e validade da janela de 12 bytes do dispatch indireto do suspeito. Esse registro verifica limites do argumento, sem ler os três contadores produzidos na GPU. A consulta KGSL traz detalhes de page fault se o kernel oferecer o ioctl. `debug.re9vis.fault=1` pede a opção de coleta no contexto FD725. O padrão é desligado e nenhum resultado de espera é substituído. `fault-report unavailable` ou `no-pagefault-listed` não exclui fault de GPU.

## UMax64 em duas etapas

Os dois produtores da EXP17 apontam para a mesma alocação. Os intervalos de 7.372.800 bytes, com inícios 524.288 e 589.824, sobrepõem 7.307.264 bytes. Em elementos de 8 bytes, o segundo começa 8.192 células depois do primeiro. O novo helper `visibility_ranges.h` valida alinhamento, identidade da alocação, aritmética e gera uma origem única com 929.792 células para uma época que compartilhe os dois intervalos. Foi verificado contra as faixas observadas e rejeita alocação diferente, desalinhamento e intervalos disjuntos.

Uma lista por endereço canônico evita duas resoluções concorrentes sobre o mesmo elemento. A afinidade de época e as dependências continuam necessárias. A redução segue desativada no jogo. Os 1.024 zeros registrados valem para as janelas amostradas e não confirmam o conteúdo dos demais pontos das faixas.

## Modo e captura

Comece com `off`. Esse modo preserva o segundo shader como na EXP16. Mantenha o QSA e a mesma ROM. Feche totalmente o Ludashi antes de mudar propriedades. Retire `TU_RE9_VIS_SKIP=1` do contêiner.

```sh
adb shell setprop debug.re9vis.skip 0
adb shell setprop debug.re9vis.shader off
adb shell setprop debug.re9vis.fault 0
adb logcat -T 1 -v threadtime -s RE9KGSL:V RE9EXP18:V RE9SPV:I "*:S" > re9-exp18-off.txt
```

Compare a cena de menu com a EXP16. Para isolar um fator, faça a execução seguinte com `debug.re9vis.shader nonuniform` e arquivo separado. `atomic` remove só a leitura e sua capability, mantendo as decorações inválidas observadas na EXP16. É um controle experimental e o validador continua a rejeitar esse módulo. `nonuniform` conserva a leitura de 64 bits que fica fora dos recursos anunciados pela FD725. `both` equivale ao shader da EXP17 e os bytes reparados são iguais. O modo normal é `off`; o marcador `shader_mode` mostra 0/off, 1/nonuniform, 2/atomic, 3/both. Registre 30–60 s após eventual travamento.
