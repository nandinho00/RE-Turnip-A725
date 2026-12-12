# Recuperação original do Cloud — RE-A725

A referência de código é 9ea641d2d0282c66a769d0728ec82b0d69fcb3ab, sobre
134b357c64283adada4d675f1276f03c12465f8b. Os demais commits acrescentam
arquivos recuperados de diretórios ignorados e evidências. Não execute o
workflow da raiz para obter a EXP21. Ele corresponde à EXP10 e prepara
novamente o diretório Mesa. Trabalhe sempre em um diretório vazio.

## EXP21 Gameplay Compatibility

O checkout Mesa remanescente em turnip_workdir/mesa tem HEAD
1c87c60187064c60a10378fa79e20debf0941f97 (gitlab.freedesktop.org/mesa/mesa).
O arquivo exp21.patch inclui 15 modificações e sete arquivos novos, inclusive
os dois arquivos de configuração do Meson. A lista integral está em exp21.files.
A árvore inclui as declarações repetidas e a instrumentação como encontradas.

### Restaurar apenas o código, em Linux, a partir da raiz desta branch

```bash
set -eu
r="$PWD/recovery"
(cd "$r" && sha256sum -c MANIFEST.sha256)
w=$(mktemp -d)
mkdir "$w/mesa"
cat "$r"/exp21/mesa.tar.gz.?? | tar xz -C "$w/mesa"
cd "$w/mesa"
git init -q
git -c core.autocrlf=false add -f .
test "$(git write-tree)" = 096de97e59922b39b0e7b6d6dec58d0a3a8dc7df
test "$(git hash-object -t commit "$r/exp21/commit.txt")" = "$(cat "$r/exp21.base")"
git apply --index --whitespace=nowarn "$r/exp21.patch"
test "$(git write-tree)" = "$(cat "$r/exp21.tree")"
echo "$w/mesa"
```

Também é possível aplicar somente exp21.patch no checkout limpo do commit
Mesa indicado. Não reaplique os scripts por cima dele. A extração das quatro
partes, os dois hashes de árvore e os 22 arquivos foram verificados. Árvore final
d47a210f5f45233339eed1ca0f6d94a58665421b. O tar preserva os fontes sem o
histórico upstream. Para manter a identificação ao usar o tar, exporte
MESA_GIT_SHA1_OVERRIDE=1c87c60187064c60a10378fa79e20debf0941f97.

### Ambiente original e empacotamento

Linux x86_64, Android NDK r29 29.0.14206865, Clang 21.0.0, alvo
aarch64-linux-android35, platform-sdk-version 36, minApi do pacote 28.
Meson 1.12.1, Ninja 1.12.1, Bison 3.8.2, Flex, pkg-config, glslangValidator,
Python 3, Mako 1.4.3, packaging 26.4, PyYAML 6.0.4, Git, zip/unzip.
Ver exp21/cmd_line.txt, intro-*.json, source.properties e git_sha1.h.
Os seis arquivos do packagecache foram conferidos em wrap.sha256
(expat 2.5.0, libarchive 3.7.2 e libxml2 2.11.6 com os respectivos patches).

Para uma futura compilação em cópia separada, colocar android-ndk-r29 e mesa
lado a lado em WORKDIR. Adequar os caminhos absolutos de android-aarch64.txt
e do prefixo após a verificação, copiar exp21/packagecache para
mesa/subprojects/packagecache e usar os valores de cmd_line.txt em
meson setup build-android-aarch64 com --cross-file android-aarch64.txt e
--native-file native.txt. As opções vazias de video-codecs e gallium-drivers
são intencionais. O alvo de Ninja é src/freedreno/vulkan/libvulkan_freedreno.so.
Copiar archives/RE-Turnip-A725-EXP10.zip diretamente para WORKDIR, pois
tools/exp21/package_gameplay.py lê seu meta.json e recebe WORKDIR como argumento.
O NDK e ferramentas de host são dependências externas ao GitHub.

O ELF encontrado tem SHA-256 5db021b4fd200f248d749df89879d8645562cf6a03327eb79c43a7f817a3daf6.
Aplicar llvm-strip --strip-unneeded do NDK em cópia produziu exatamente o
vulkan.ad07XX.so do ZIP, SHA-256 096707e98bf2222006595df587fb2b867e44227cfef0f0432edd127b100d791c.
O ZIP tem SHA-256 b2fe46bf09826a9a3b8058ace6773bca37beb47ba056ce876b997129b21c0cba.
Nenhum dos 22 arquivos tem data posterior ao ELF. Não há atestado de build
original vinculando cada fonte ao ELF. Não houve recompilação ou comprovação
de reprodutibilidade binária a partir do zero.

## Comparação com Cloud-Recovery

Comparação bff0e1263bf7c85edc21f3717469a503f33bed89 → 9ea641d, antes dos
arquivos de recuperação, em cloud-comparison.txt. Seis caminhos divergem.
Somente Cloud-Recovery tem tools/build_exp21.sh e .github/workflows/build_exp21.yml.
Somente o original tem patches/vkd3d/0002-re9-visibility-diagnostic.patch.
O original acrescenta packaging e pyyaml ao workflow geral, referências no
README e ativa os patches 0001 e 0004 no build_turnip.sh (EXP10 em vez de EXP06).

Reaplicando apenas a transformação de fontes de tools/build_exp21.sh em Mesa limpo
(0001, 0004, ajustes NDK, tools/exp20/apply.py e tools/exp21/apply_gameplay.py)
com as configurações recuperadas, a árvore foi 44dc222a92c535120952fe2dcc9f5f3f1479bcfc.
Divergem tu_re9_visibility.cc, tu_device.h, tu_knl_kgsl.cc e tu_pipeline.cc.
Intercalar tools/exp21/apply_contract.py antes de apply_gameplay.py recuperou
tu_re9_visibility.cc e produziu a16c11baf42dd99d76ee6eec2d9b2fd6ac82f390.
Restam 85 linhas do original nos outros três arquivos, com declarações
repetidas, registro KGSL e auditoria NIR. after-contract.diff documenta o delta
e foi verificado no índice. Não aplicar sobre exp21.patch. A diferença de
fontes não determina por si só o efeito visual ou a causa dos travamentos.

## Demais experimentos

- archives contém 19 ZIPs com CRC verificado e SHA-256, EXP07–24 e duas EXP20.
  EXP07 traz NIR FP16, EXP08 testa UBWC, EXP09 sysmem e EXP10 cache FD725.
  Ver patches/re-a725, tools/exp11 até exp21 e docs para as etapas seguintes.
- auto preserva o tar PixelyIon 844d7f8b8f283476bc8fea7c07a40fab708e97f3,
  a referência EXP22 e reference-exp23. Os oito hashes da referência EXP22
  conferem. workspace.patch é o delta residual dos arquivos rastreáveis de
  mesa-auto contra esse tar, não uma atribuição à EXP24. Ver tools/exp22 e
  tools/exp24 para NonUniform e espera de registradores GMEM.
  A EXP25 aparece em docs/RE-A725-exp25-comparacao-vulkan.md, sem ZIP próprio.
  Não há um checkout integral independente para cada etapa histórica.
- vkd3d contém dois deltas separados sobre VKD3D-Proton
  91320c71a02fcd8852d427c73c8e7cd2351cdb14, trace para /workspace/vkd3d-proton
  e ludashi para turnip_workdir/vkd3d-ludashi-base/source. Aplicar individualmente
  com git apply --index no upstream limpo e comparar git write-tree com o .tree.
  Ambos foram conferidos no índice. Os arquivos .modules registram submódulos,
  com sinal negativo quando não inicializados. Ver também tools/vkd3d,
  patches/vkd3d, tests/atomic64 e tools/visibility. O estado interrompido não
  implica uma compilação acabada. R01–R13 externos não foram identificados
  neste workspace. Logs privados, anexos e caches pessoais ficaram na cópia local.
