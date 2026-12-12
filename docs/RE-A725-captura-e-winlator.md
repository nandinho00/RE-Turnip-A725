# Captura DXIL e teste da EXP10 no Winlator

## Hardware já validado

O Probe02 passou no POCO F5, Adreno 725 (`0x07030002`), com o driver proprietário Qualcomm (ID 8, versão bruta `0x80320046`, build `4e394f1848`, Vulkan 1.3.284). Foram 32 rodadas de CAS com 4.096 invocações por rodada e três casos de soma. O dispositivo anunciou `shaderInt64=1`, `shaderBufferInt64Atomics=0` e `shaderSharedInt64Atomics=0`. A validação cobre o CAS de domínio restrito e o contador dos probes. A mesma execução com Turnip ainda precisa ser feita.

## 1. Capturar DXIL do jogo

Faça primeiro no RE9, com o QSA e o Turnip que já chegam ao menu. No Winlator, use o mesmo atalho que efetivamente inicia o jogo.

1. Crie uma pasta gravável e visível no Wine dentro do diretório que já recebeu `vkd3d.log.txt`, por exemplo `re9-dxil`.
2. No editor de variáveis do atalho, use **nome** `VKD3D_SHADER_DUMP_PATH` e **valor** `./re9-dxil`. A pasta precisa existir antes do lançamento. Se o diretório de trabalho for diferente, use o caminho Windows completo da pasta já criada. Mantenha `VKD3D_LOG_FILE=./vkd3d.log.txt`.
3. Feche e reabra o contêiner. Reproduza do início até o menu ou até as faixas. Busque arquivos `*.dxil`, incluindo `*.lib.dxil`, e guarde o log da mesma execução. Use uma pasta diferente para cada jogo.

O nome da variável foi encontrado no WCP original. O upstream usa a variável para gravar os shaders antes de sua tradução, mas a escrita no fork QSA precisa ser confirmada no aparelho. Se a pasta continuar vazia, informe o caminho usado e mande o log. Isso não comprova ausência de Atomic64.

Para uma triagem sem compartilhar os binários dos shaders, rode no host com DXC:

```sh
python3 inventory_dxil.py --dxc /caminho/dxc /caminho/re9-dxil/*.dxil > inventario-re9.jsonl
```

Registre o jogo, a versão e a cena da captura. O inventário diferencia operações com handle de recurso e operações por ponteiro. Ele não resolve aliases nem prova que um caminho estático foi executado. Para implementar um lowering seguro, também é preciso identificar os recursos, outros acessos ao mesmo endereço e a sincronização. Um resultado referenciado no DXIL impede tratar a operação apenas como uma redução que entrega o total no fim do despacho.

## 2. Rodar as mesmas operações com a EXP10

Extraia o pacote Winlator em uma pasta compartilhada. Use o mesmo contêiner e a mesma seleção **RE-Turnip A725 EXP10 Cache Sync** que usaria para iniciar o jogo. Abra `run-turnip.cmd` pelo Wine nesse contêiner. Ele gera `probe-exp10.txt` ao lado dos arquivos. Se preferir o prompt Windows, execute:

```bat
run-probe-winlator-x64.exe --require-turnip indexed-cas-vkd3d.spv cas
run-probe-winlator-x64.exe --require-turnip split-counter-vkd3d.spv
```

O executável é Windows x64 e usa a Vulkan do Wine, sem depender do VKD3D. O teste exige o ID Vulkan de Mesa Turnip. Se um wrapper mascarar o ID, a recusa também será registrada. Confirme a EXP10 no gerenciador, pois o ID do driver identifica a família Turnip e não o ZIP específico. Envie `probe-exp10.txt` inteiro. Os dois shaders são cópias idênticas aos do ZIP Probe02 para Termux.

A lógica de recusa foi testada no Lavapipe e o executável PE foi inspecionado. O Winlator e a Adreno não estão disponíveis no ambiente de compilação.

## 3. Compilar referência VKD3D ARM64X

O trabalho usa o checkout upstream `91320c71a02fcd8852d427c73c8e7cd2351cdb14`, com o patch de alocação de descritores já descrito nas notas de integração. Toolchain verificada: LLVM-MinGW UCRT `20261202`, arquivo Linux x86-64 com SHA-256 `a6e2251b0e80035795726afe6b8f5be7c095826ff28434188ce18c4b82f0802b`. Use os submódulos fixados, Meson, Ninja, WIDL e glslang.

```sh
meson setup /tmp/a725-vkd-arm64x --cross-file build-arm64x.txt \
  -Dbuildtype=release -Denable_tests=false -Denable_extras=false
ninja -C /tmp/a725-vkd-arm64x
```

O perfil upstream usa ARM64EC como alvo da toolchain e `-marm64x` para gerar DLLs ARM64X. Uma build de referência bem-sucedida verifica o caminho de compilação, enquanto a seleção e a execução das DLLs no Winlator exigem validação adicional. O novo WCP deve aguardar a identificação das operações dos jogos e os testes da implementação correspondente.

A compilação de referência terminou. O `llvm-readobj` confirmou imagens ARM64X (0xA64E), visão ARM64EC (0xA641) com metadados CHPE e exports D3D12 nas duas DLLs. Os binários ficam em `turnip_workdir/vkd3d-arm64x-reference-91320c7/`. Ainda não foram executados no Winlator e não incluem lowering de Atomic64 do jogo.
