# Base EXP22 e correção seletiva EXP23

O teste no POCO F5 confirmou gameplay na EXP22 com QSA b0d014f. As
pausas em 0 FPS são temporárias nessa execução. A sessão retomou o
gameplay. A correção de FP16 não teve efeito visual perceptível. Esses
são resultados do dispositivo, sem atribuição da causa das pausas.

A base de desenvolvimento RE-A725 é EXP22, fonte Auto
844d7f8b8f283476bc8fea7c07a40fab708e97f3. A cópia de referência em
turnip_workdir/reference-exp22 contém o ZIP testado, o tarball do fork,
os patches, a receita, os arquivos de cross-compilação, as opções Meson e
SHA256SUMS. O arquivo shader e a árvore EXP22 não recebem a mudança
experimental de forma permanente. O ZIP EXP21 e o código UMax64 continuam
disponíveis no workspace.

## EXP23 Auto NonUniform

A primeira mudança portada é restrita ao compute shader QSA identificado
como a364b03f109a0ac2. Corrige 14 OpDecorate que usavam Volatile onde o
módulo original usava NonUniform. A verificação exige tamanho, hash e
padrão de instruções exatos. A transformação passa o SPIR-V corrigido ao
compilador somente no perfil FD725 com chip ID baixo 0x07030002. Cobre um
VkShaderModule com bytecode ou um create-info inline na primeira posição.
Um caminho que só fornece identificador de módulo não tem bytes para
aplicar a transformação. Selecionar o ZIP e ver a mesma imagem não
comprova que o módulo corrigido foi usado.

A alteração conserva o AtomicLoad original do QSA. A redução UMax64 em
dois passes permanece guardada até que seu ciclo de memória possa ser
validado. Não foram portadas as alterações globais de cache, readbacks nem
ablação. A EXP23 mantém a política de cache e submissão da EXP22.

O teste local comparou o SPIR-V palavra por palavra, confirmou exatamente
14 mudanças e rejeitou um módulo alterado. O resultado passou no
spirv-val para Vulkan 1.3. O objeto ARM64 compilou e o ZIP foi verificado.
A confirmação de melhora visual e preservação do gameplay é no aparelho.

## Comparação no POCO F5

Use EXP22 como controle e EXP23 com o mesmo QSA b0d014f, contêiner e cena
de gameplay. Registre se entra na cena, como a geometria aparece e se as
pausas retomam. Não é necessário log para comparar a imagem.

Se ocorrer nova pausa ou erro, o CMD pode registrar as mensagens
disponíveis no Android com:

```bat
adb logcat -T 1 -v threadtime > re9-exp23-gameplay.txt
```

Inicie antes de entrar na cena. Depois da pausa, deixe retomar ou
registre o encerramento e pressione Ctrl+C. A EXP22 e a EXP23 podem
reportar erros Vulkan e mensagens Mesa, incluindo KGSL timestamp wait
failed quando essa rotina detecta um erro fatal. O log é incidental.
Esses binários não contêm o monitor RE9KGSL, RE9CONTRACT, readbacks ou
contadores de submissão do Banner. Uma pausa sem mensagem de erro não
gera registro de retomada pelo driver.
