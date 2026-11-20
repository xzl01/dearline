#!/usr/bin/env bash
# 精简 macOS 分发包：只保留 arm64，删除未使用的 QML 样式/模块和 framework。
# 用法: scripts/prune-macos-bundle.sh <App.app> [arch]
set -euo pipefail

APP="${1:?usage: prune-macos-bundle.sh <App.app> [arch]}"
ARCH="${2:-arm64}"
QML="$APP/Contents/Resources/qml"
FW="$APP/Contents/Frameworks"

if [[ ! -d "$FW" || ! -d "$QML" ]]; then
    echo "prune: 缺少 Frameworks 或 qml 目录: $APP" >&2
    exit 1
fi

# 1) 官方 Qt 是 universal，我们只发 Apple Silicon，删掉 x86_64 slice。
thinned=0
while IFS= read -r -d '' f; do
    archs="$(lipo -archs "$f" 2>/dev/null || true)"
    if [[ "$archs" == *"$ARCH"* && "$archs" == *"x86_64"* ]]; then
        if lipo -thin "$ARCH" "$f" -output "$f.thin" >/dev/null 2>&1; then
            mv "$f.thin" "$f"
            thinned=$((thinned + 1))
        fi
    fi
done < <(find "$APP" -type f -print0)
echo "prune: 已精简 $thinned 个 universal 二进制为 $ARCH"

# 2) 只保留实际用到的 QML 模块/样式。应用固定 Fusion 样式。
rm -rf "$QML/QtQuick/Particles" "$QML/QtQuick/VectorImage" "$QML/QtQuick/LocalStorage" \
       "$QML/QtQuick/NativeStyle" "$QML/QtQuick/Effects" "$QML/QtQuick/tooling" \
       "$QML/QtQuick/Shapes/DesignHelpers" "$QML/QtQuick/Controls/designer" \
       "$QML/QtQuick/Controls/FluentWinUI3" "$QML/QtQuick/Controls/Universal" \
       "$QML/QtQuick/Controls/iOS" "$QML/QtQuick/Controls/Material" \
       "$QML/QtQuick/Controls/Imagine" "$QML/QtQuick/Controls/macOS" \
       "$QML/QtQuick/Controls/Native" "$QML/QtQml/Models" "$QML/QtQml/DesignSupport" \
       "$QML/QtQml/WorkerScript" "$QML/QtQml/XmlListModel" "$QML/Qt/test" "$QML/Qt/labs"

# 3) 从主程序、插件和保留的 QML plugin 反推 framework 依赖闭包。
deps="$(mktemp)"
trap 'rm -f "$deps"' EXIT
collect() {
    otool -L "$1" 2>/dev/null | grep -o '@rpath/Qt[^/]*\.framework' \
        | sed 's|@rpath/||;s|\.framework||' || true
}
roots() {
    find "$APP/Contents/MacOS" -type f -print0
    find "$APP/Contents/PlugIns" -type f -print0 2>/dev/null
    find "$QML" -type f \( -name '*.dylib' -o -perm -111 \) -print0 2>/dev/null
}
while IFS= read -r -d '' f; do
    if file "$f" 2>/dev/null | grep -q 'Mach-O'; then
        collect "$f" >> "$deps"
    fi
done < <(roots)
sort -u "$deps" -o "$deps"
previous=0
while true; do
    current="$(wc -l < "$deps" | tr -d ' ')"
    while IFS= read -r name; do
        bin="$FW/$name.framework/Versions/A/$name"
        [[ -f "$bin" ]] && collect "$bin"
    done < "$deps" | sort -u > "$deps.new"
    cat "$deps" "$deps.new" | sort -u > "$deps.merge"
    mv "$deps.merge" "$deps"
    merged="$(wc -l < "$deps" | tr -d ' ')"
    [[ "$merged" == "$previous" ]] && break
    previous="$merged"
    [[ "$merged" == "$current" ]] && break
done

# 兜底：绝不允许把 Qt 基础框架删掉。
for required in QtCore QtGui QtQml QtQuick QtNetwork QtSql; do
    grep -qx "$required" "$deps" || echo "$required" >> "$deps"
done
sort -u "$deps" -o "$deps"

for dir in "$FW"/*.framework; do
    [[ -d "$dir" ]] || continue
    name="$(basename "$dir" .framework)"
    if ! grep -qx "$name" "$deps"; then
        rm -rf "$dir"
    fi
done
rm -f "$deps.new"

# 某些 Qt 官方 framework（如 QtWebEngineCore）带一个空的 Versions/Resources，
# codesign --strict 会把它当成非法版本目录。删除后 framework 结构才标准。
find "$FW" -path '*/Versions/Resources' -type d -prune -exec rm -rf {} + 2>/dev/null || true

echo "prune: 保留 $(ls "$FW" | wc -l | tr -d ' ') 个 framework，$(du -sh "$QML" | awk '{print $1}') QML"
