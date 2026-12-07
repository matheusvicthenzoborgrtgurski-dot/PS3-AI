#!/usr/bin/env bash
set -euo pipefail

: "${PS3DEV:?PS3DEV nao definido}"
APPID="PS3AI0001"
TITLE="PS3 AI - Retro Assistant"
CONTENTID="UP0001-${APPID}_00-0000000000000000"
PKG_DIR="build/pkg"
RAW_PKG="build/PS3-AI-raw.pkg"
FINAL_PKG="build/PS3-AI.pkg"

for tool in make_self_npdrm sfo pkg package_finalize; do
    command -v "$tool" >/dev/null 2>&1 || {
        echo "ERRO: ferramenta ausente: $tool"
        exit 1
    }
done

test -s PS3-AI.elf
test -s "$PS3DEV/bin/sfo.xml"
test -s "$PS3DEV/bin/ICON0.PNG"

rm -rf "$PKG_DIR"
mkdir -p "$PKG_DIR/USRDIR"

# EBOOT.BIN precisa ser gerado com o Content ID do aplicativo.
make_self_npdrm PS3-AI.elf "$PKG_DIR/USRDIR/EBOOT.BIN" "$CONTENTID"
cp "$PS3DEV/bin/ICON0.PNG" "$PKG_DIR/ICON0.PNG"
sfo --title "$TITLE" --appid "$APPID" -f "$PS3DEV/bin/sfo.xml" "$PKG_DIR/PARAM.SFO"

# O arquivo de configuracao da ponte NAO entra no pacote.
pkg --contentid "$CONTENTID" "$PKG_DIR/" "$RAW_PKG"
cp "$RAW_PKG" "$FINAL_PKG"
package_finalize "$FINAL_PKG"

test -s "$FINAL_PKG"
echo "PKG criado: $FINAL_PKG"
