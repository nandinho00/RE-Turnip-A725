#!/bin/sh
set -eu
if [ "$#" -ne 1 ]; then
    echo "Uso: sh install-layer.sh pacote.do.winlator" >&2
    exit 2
fi
package=$1
case "$package" in *[!a-zA-Z0-9_.]*|'') exit 2 ;; esac
cd "$(dirname "$0")"
adb shell pm path "$package" | grep '^package:' >/dev/null
if [ -e restore-re9-settings.sh ]; then
    echo 'Já existe restore-re9-settings.sh. Restaure a configuração anterior antes de reinstalar.' >&2
    exit 1
fi
adb install -r ./RE9-Visibility-Layer-Android.apk
{
    echo '#!/bin/sh'
    echo 'set -eu'
    for key in enable_gpu_debug_layers gpu_debug_app gpu_debug_layers gpu_debug_layer_app; do
        value=$(adb shell settings get global "$key" | tr -d '\r')
        if [ "$value" = null ]; then
            printf 'adb shell settings delete global %s\n' "$key"
        else
            case "$value" in *[!a-zA-Z0-9_.:,\ -]*) echo "Valor inesperado em $key" >&2; exit 1 ;; esac
            printf "adb shell \"settings put global %s '%s'\"\n" "$key" "$value"
        fi
    done
    printf 'adb shell am force-stop %s\n' "$package"
} > restore-re9-settings.sh
adb shell settings put global gpu_debug_app "$package"
adb shell settings put global gpu_debug_layers VK_LAYER_RE9_visibility
adb shell settings put global gpu_debug_layer_app org.re9vis.layer
adb shell settings put global enable_gpu_debug_layers 1
adb shell am force-stop "$package"
echo 'Abra o Winlator manualmente com o RE9 e acompanhe o log RE9VIS.'
