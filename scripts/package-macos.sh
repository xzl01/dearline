#!/usr/bin/env bash
# 构建并打包 macOS 版本（Apple Silicon，ad-hoc 签名）。
# 用法: QT_PREFIX=/path/to/Qt/6.12.0/macos scripts/package-macos.sh
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QT_PREFIX="${QT_PREFIX:-$ROOT/.qt-6.12/6.12.0/macos}"
BUILD_DIR="${BUILD_DIR:-$ROOT/build-mac}"
APP="$BUILD_DIR/Dearline.app"
VERSION="0.1.0"
DIST="$ROOT/dist"
ZIP="$DIST/Dearline-${VERSION}-macOS-arm64.zip"

if [[ ! -x "$QT_PREFIX/bin/macdeployqt" ]]; then
    echo "找不到 Qt: $QT_PREFIX" >&2
    echo "请设置 QT_PREFIX 指向 Qt 6.12 macOS 目录" >&2
    exit 1
fi

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$QT_PREFIX"
cmake --build "$BUILD_DIR" -j"${JOBS:-8}"

# 清理上一次的签名，避免 macdeployqt 在校验旧签名时中断。
find "$APP/Contents" -name _CodeSignature -type d -prune -exec rm -rf {} + 2>/dev/null || true
codesign --remove-signature "$APP" 2>/dev/null || true

# 部署 Qt frameworks；插件与 QML 手动复制。避免 macdeployqt 扫描
# 大量 QML / 可选 SQL 插件时长时间阻塞。
"$QT_PREFIX/bin/macdeployqt" "$APP" -always-overwrite -no-plugins -no-strip

mkdir -p "$APP/Contents/PlugIns/platforms" "$APP/Contents/PlugIns/imageformats" \
         "$APP/Contents/PlugIns/sqldrivers"
for plugin in \
    "platforms/libqcocoa.dylib" "platforms/libqminimal.dylib" "platforms/libqoffscreen.dylib" \
    "imageformats/libqgif.dylib" "imageformats/libqico.dylib" "imageformats/libqjpeg.dylib" \
    "sqldrivers/libqsqlite.dylib"; do
    src="$QT_PREFIX/plugins/$plugin"
    if [[ -f "$src" ]]; then
        mkdir -p "$APP/Contents/PlugIns/$(dirname "$plugin")"
        ditto "$src" "$APP/Contents/PlugIns/$plugin"
    fi
done

rm -rf "$APP/Contents/Resources/qml"
mkdir -p "$APP/Contents/Resources/qml"
for module in QtQuick QtQml Qt; do
    if [[ -d "$QT_PREFIX/qml/$module" ]]; then
        ditto "$QT_PREFIX/qml/$module" "$APP/Contents/Resources/qml/$module"
    fi
done

xattr -cr "$APP" 2>/dev/null || true
codesign --force --deep --sign - "$APP"
# Finder 里显示的“修改日期”取 bundle 目录时间，签名后刷新成当前时间，避免看起来像旧构建。
touch "$APP"

mkdir -p "$DIST"
rm -f "$ZIP"
ditto -c -k --sequesterRsrc --keepParent "$APP" "$ZIP"

# 同时在 dist/ 放一份可直接双击的 .app（每次覆盖，避免留下旧构建）。
rm -rf "$DIST/Dearline.app"
ditto "$APP" "$DIST/Dearline.app"
echo "已生成 $ZIP"
echo "校验: shasum -a 256 $ZIP"
