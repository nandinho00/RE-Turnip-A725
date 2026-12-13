# EXP21 MR45752 NoForcedFlushall

O desenvolvedor relatou gameplay com renderização incompleta ao retirar a imposição e aplicar a MR completa. Esta variante reproduz as mudanças descritas. Sem comparação com o binário dele ou teste local no POCO F5.

## Auditoria

* build_turnip.sh:220 inclui patches/re-a725/0004-fd725-conservative-cache-flushes.patch. A recuperação EXP21 já contém esse trecho. A MR completa modifica common e ir3 e conserva a imposição.
* O único ponto que força o conjunto é tu_cmd_buffer.cc:366–373 na EXP21 e na MR completa. tu6_emit_flushes testa TU_DEBUG(FLUSHALL) OU A7XX com os 32 bits inferiores do chip iguais a 0x07030002. Isso abrange 0xffff07030002. Não altera a variável de ambiente. Acrescenta ALL_CLEAN e ALL_INVALIDATE, incluindo CCU, UCHE, invalidação bindless CS/GFX e esperas do CP conforme tu_cmd_buffer.h:245. Não equivale a SYNCDRAW ou ao fullsync do IR3.
* tu_emit_cache_flush chama o emissor em cs mesmo com máscara vazia. tu_emit_cache_flush_renderpass em draw_cs retorna cedo quando não há bits pendentes para emitir e tu_env.debug é zero. Assim, a imposição antiga só atuava quando o emissor era atingido. TU_DEBUG=flushall torna a máscara de debug não nula e pode atingir mais pontos no render pass. Não é reprodução exata do binário antigo.
* tu_util.cc:35,72,132–155 e tu_util.h:28,49 registram, carregam e consultam o bit 9. TU_DEBUG_FILE também pode ativá-lo. Sem variável, os_get_option pode consultar propriedades Android, inclusive debug.mesa.tu.debug e debug.mesa.tu.debug.file. Reinicie o processo após trocar opções.
* A inicialização do estado de cache e o cálculo de dependências ainda podem pedir limpezas ou invalidações amplas. O readback opcional de tu_re9_visibility.cc:779 pede ALL_CLEAN e WAIT_FOR_IDLE. O monitor KGSL não habilita flushall. Nenhum desses caminhos foi modificado.
* A MR altera prefetch, desvios no early preamble e reúso de GPR em alias.tex. Nenhuma das três opções lê o bit FLUSHALL. Invalidações de descritores e esperas extras podem mudar o custo e a ordem temporal das operações. A relação causal com DEVICE_LOST continua aberta.

## Reprodução

Restaurar [EXP21](../../../recovery/README.md) na árvore d47a210f5f45233339eed1ca0f6d94a58665421b sobre Mesa 1c87c60187064c60a10378fa79e20debf0941f97. Aplicar com git apply --index o [port completo](../exp21-mr45752.patch) para obter d88aa282a0a6bf8c1c31728003b3270af97f50d9 e depois NoForcedFlushall.patch para obter a3e557ed59ad4c1ead699655250c62776a0d2e32. A última mudança reverte somente 0004. O arquivo tu_cmd_buffer.cc voltou ao conteúdo upstream. Não rodar o workflow da raiz por cima.

Compilação Ninja incremental com opções Meson, compiladores e versões de dependências conferidos contra recovery/exp21. Usar flags e opções de configuração de ../isolated/build.sh sem aplicar variantes isoladas. Empacotar com python3 package.py CAMINHO_BUILD CAMINHO_NDK. O Build ID de verification.txt alimenta o UUID de pipelines e cache de disco do Turnip. O marcador genérico EXP21 foi preservado. Não há marcador novo no código.

## Controle inicial

Selecionar o pacote NoForcedFlushall no Ludashi com NX02v1 e os dois skips em 1, conforme [configuração comum](../isolated/README.md). Remover TU_DEBUG e TU_DEBUG_FILE, sem fullsync, fresh, overrides ou dumps. Não usar os marcadores MR-A/B/C. Registrar se alcançou menu e gameplay, geometria e eventual primeiro erro. Para comparação manual opcional, alterar apenas TU_DEBUG=flushall e reiniciar o contêiner. A identidade de cache é da build, não de cada opção de execução.
