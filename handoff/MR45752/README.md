# EXP21 MR45752 — ensaio com NX02v1

Base Mesa 1c87c60187064c60a10378fa79e20debf0941f97 com a árvore EXP21
d47a210f5f45233339eed1ca0f6d94a58665421b. Árvore após o port
d88aa282a0a6bf8c1c31728003b3270af97f50d9. Os seis arquivos modificados
são de configuração Freedreno e IR3. SHA-256 do anexo original
e2dc5ebfec0ce3df94d85caf104f77c0f7b234e102ab43e7aafeb17743410a74.

* 70fcc26da84c2ea077ff38b51e0386f9dda0e80f restringe o prefetch de descritores ao fragment no a7xx gen1.
* 77145eca5a2aab82f8ccbca6fb1424cc3f52022b inibe early preamble com desvios condicionais.
* 2f587e87db9c6b265e5ee7dec052e888ec7f6ce6 impede reutilização de GPRs nos grupos alias.tex.

Os hunks de IR3 foram aplicados diretamente. A tabela, os campos e o mapeamento
QCTDD foram adaptados ao layout original. A EXP21 já continha uma restrição de preâmbulos
com endereçamento relativo via QCTDD10789828 em outros perfis. Esse teste não cobre o novo
caso de ramificação. A EXP21 permitia prefetch fora de FS e reúso de GPRs.
Mantido o escopo a7xx_gen1 do patch. Ambas as entradas FD725 usam __info26.

## Reprodução

Reconstruir EXP21 conforme [recovery](../../recovery/README.md) em cópia
isolada. Antes do Meson, aplicar git apply --index com exp21-mr45752.patch
e conferir git write-tree. Usar a mesma configuração release NDK r29 e
MESA_GIT_SHA1_OVERRIDE=1c87c60187064c60a10378fa79e20debf0941f97.
Após Ninja, executar python3 package.py CAMINHO_BUILD CAMINHO_NDK.
O verificador lê a tabela gerada e compara o Build ID com o ELF original.
A chave tu_device_get_cache_uuid usa disk_cache_get_function_identifier
com HAVE_DL_ITERATE_PHDR e sem TU_BUILD_ID_OVERRIDE. A chave alimenta
pipelineCacheUUID e o cache de disco. O marcador EXP21 GAMEPLAY ACTIVE
é herdado e sozinho não distingue os dois pacotes.

## Primeiro teste

Importar o ZIP sem extrair, selecionar EXP21 MR45752 no Ludashi e reiniciar
o contêiner com VKD3D NX02v1. Remover IR3_SHADER_DEBUG e VKD3D_SHADER_DUMP_PATH.
Manter os demais ajustes da captura anterior. O modo fresh abaixo descarta
o identificador e o SPIR-V em cache para os dois hashes quando há bytecode.

```ini
VKD3D_RE9_NX02=1
VKD3D_RE9_A725_BYPASS=1
VKD3D_RE9_SKIP_SUSPECT=1
VKD3D_RE9_SKIP_SUSPECT2=0
VKD3D_RE9_SUBGROUP_MIN=1
VKD3D_SHADER_MODEL=6_6
VKD3D_RE9_FRESH_SHADER=1
VKD3D_DEBUG=err
VKD3D_LOG_FILE=./nx02-mr45752.log
```

Verificar fresh compile para d4a17001fc5d0f80 e b677d48c0873c782,
skip=1 para Shadow e skip=0 para Cluster. Registrar a transição do menu,
o carregamento, a geometria e o primeiro vr=-4 se ocorrer. Uma submissão
aceita não comprova conclusão. Ver resultado físico abaixo.
Para reverter, selecionar a EXP21 original e retirar FRESH_SHADER.

## Resultado físico informado em 12/12/2026

POCO F5, congelamento após compilação, antes do menu. Os dois logs VKD3D
confirmam fresh compile para ambos, identifier-size=0, Cluster permitido
e Shadow ignorado. Todos os 36 registros nx_observe com hash mapeiam
2064 bytes no offset 184320. Cada execução reutiliza uma mesma faixa
nas amostras dos dois shaders. Os fills de zeros são comandos registrados.

| VKD3D | Cluster / Shadow observados | Último Cluster em last-observed | Primeira espera -4 |
|---|---|---|---|
| TXT avulso | 10 / 11 | 51333 | linha 82, alvo 58742 |
| TXT no ZIP | 6 / 9 | 66798 | linha 67, alvo 76170 |

No ZIP, submit 66798 retornou 0 com sinal solicitado 76162 no mesmo
semáforo da espera 76170. No avulso, 51317 retornou 0 com sinal 58725,
sem retorno individual demonstrado para 51333. Não há prova de conclusão
ou identificação do comando que causou a perda. Falhas de apresentação,
transferências e resets de allocator aparecem depois do primeiro -4.

Wine 17h21 registra pressão Scudo na linha 1723 e consulta da opção de
perda do dispositivo na 11173. Wine 17h29 registra OUT_OF_DATE na 863,
consulta vendor.mesa.vk.abort.on.device.loss na 864, falha de mapeamento
Scudo na 869 e vkAllocateCommandBuffers -1 na 873. A consulta ocorre nos
caminhos de perda em vk_device.c e vk_queue.c. A ordem das mensagens não
prova causalidade. Sem relógio comum ou Build ID nesses logs, evitar
pareamento definitivo dos arquivos e atribuição a uma quirk específica.

Controle proposto com o mesmo pacote, fresh mantido e apenas
VKD3D_RE9_SKIP_SUSPECT2 alterado para 1. Sem fullsync ou dumps.

## Controle com os dois skips, Wine 17h40

NX02v1 registrou fresh compile para ambos, 15 amostras skip=1 por hash e
nenhum skip=0. A primeira espera perdida foi na linha 98, alvo 68828.
Últimos registros Shadow 60288 e Cluster 60284, ambos omitidos. Entre os
retornos amostrados, 20 foram aceitos e 8 retornaram -4, o primeiro destes
na linha 131, submit 60291. As mensagens de listas pendentes começam
na linha 163 e chegam a 446. O erro também ocorre sem os dois dispatches
observados. Isso não identifica o trabalho que causou a perda.

Wine registra a consulta de perda do dispositivo na linha 850, OUT_OF_DATE
na 851, pressão Scudo na 852 e erro de mapeamento por falta de memória
na 854. Sem relógio compartilhado. As imagens mostram blocos azuis e
brancos nas primeiras tentativas, com 10,28 e 10,63 de 10,90 GB usados.
O relato inclui menu corrompido e congelamento no carregamento. Não há
vínculo inequívoco de cada imagem a uma execução do log.

Comparação pendente com EXP21 original, mesmo NX02v1, fresh e ambos os
skips. Evitar alternar FD_DEV_FEATURES no mesmo pacote sem isolar caches.
As três chaves estão no parser gerado, mas não há inclusão explícita
delas no UUID do cache em tu_device_get_cache_uuid.

## EXP21 original com NX02v1, 17h59

O jogador recuperou o gameplay, com menu sem renderização e ausência
de personagens e da maior parte do cenário. Ambos os hashes têm 16
registros skip=1, override=1 wave=64. Os 26 retornos amostrados foram
vr=0. Sem perda de dispositivo ou erro Scudo nos anexos. O SURFACE_LOST
na linha 3036 do Wine aparece após a desconexão X11 na 3029.

A comparação com 17h40 não isolou o driver. Nas linhas 2 a 5 do VKD3D
original há spirv-size=0 identifier-size=32 para ambos, sem fresh compile.
Na MR45752 houve SPIR-V de 36520 e 35828 bytes com identifier-size=0.
O caminho fresh também requer bytecode disponível e hash reconhecido.
Não se pode deduzir a variável definida apenas da ausência da mensagem.
Os 18 avisos de blend inteiro aparecem nos dois testes.

As 32 associações usam o mesmo VkBuffer, com 30 no offset 184320
e duas no 249856, uma por hash. A distância de 65536 bytes supera
o range de 2064. As regiões amostradas não se sobrepõem. Os 24 fills
registrados cobrem a primeira região. A cota impede concluir algo sobre
a inicialização da segunda. Nenhum skip comprova execução.

Controle sugerido na MR45752 com ambos os skips, NX02v1, sem forçar fresh,
sem apagar caches. Conferir os identificadores antes de comparar.

## Série test1–test4 de 12/12, sem marcador fresh

Os oito logs foram lidos. Em todas as execuções NX02v1 registrou os
dois hashes com spirv-size=0, identifier-size=32 e override=1 wave=64.
Esse é o caminho por identificador observado na EXP21 das 17h59. Não
prova acerto no cache interno do Turnip. O wrapper reporta 26.99.99
sem identificar o ELF. Os nomes dos arquivos não autenticam o pacote.

| ZIP e início Wine | Amostras skip=1 por hash | Primeira espera -4 (linha / alvo) | Wine |
|---|---:|---|---|
| test1 18h15 | sem registros | 6 / 5933 | consulta de perda 640, Scudo OOM 667 |
| test2 18h17 | 14 | 94 / 65833 | consulta 850, malloc falhou 856, mmap OOM 859 |
| test3 23h28 | sem registros | ausente | CrashReport.exe falhou ao consultar PerformanceCounter, 810–819 |
| test4 23h31 | 12 | 90 / 81316 | consulta 862, pressão Scudo 864, sem OOM explícito |

Em test1 a espera falhou antes de qualquer registro dos despachos
monitorados. Em test2 e test4 as últimas observações também têm skip=1
para ambos. Não há amostra skip=0. O retorno -4 reaparece sem fresh
e sem evidência de execução dos suspeitos. A causa inicial continua
indeterminada. Em test3 o log VKD3D termina nas pipelines. A exceção
do relatório de falha não identifica a falha original do jogo.
Atribuição por driver e etapa visual dependem da confirmação do jogador.

### Confirmação do jogador
test1 a test4 usaram EXP21 MR45752 e VKD3D NX02v1 sem mudança intencional
de configuração. A identificação vem do jogador. A variação de erros ocorreu
entre execuções da mesma combinação. As etapas visuais individuais permanecem
sem confirmação. A investigação NX02 e a observação de fullsync permanecem
em [NX02](../NX02.md).

[MR-A, MR-B e MR-C independentes](isolated/README.md) — builds com a configuração verificada da EXP21 e ambos os skips no protocolo inicial.
