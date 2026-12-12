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
aceita não comprova conclusão. Sem teste físico até o momento.
Para reverter, selecionar a EXP21 original e retirar FRESH_SHADER.
