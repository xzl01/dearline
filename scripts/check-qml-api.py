#!/usr/bin/env python3
"""检查 QML 与 C++ 的接口契约：

1. QML 里调用的 app./store. 方法必须在 C++ 侧 Q_INVOKABLE / public slots 中暴露；
2. QML 里读取的 app./store. 属性必须是 Q_PROPERTY；
3. Connections { target: app/store } 里的 onXxxChanged 处理器必须对应真实信号。

QML 调用不存在的方法/属性时不会编译报错，只在运行时报 TypeError，
截图脚本里很容易漏掉，所以这里把它们变成可失败的测试。

用法: scripts/check-qml-api.py [仓库根目录]
"""

import glob
import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(path):
    return open(path, encoding="utf-8").read()


def section(text, start_marker, end_markers):
    index = text.find(start_marker)
    if index < 0:
        return ""
    start = index + len(start_marker)
    end = len(text)
    for marker in end_markers:
        pos = text.find(marker, start)
        if pos >= 0:
            end = min(end, pos)
    return text[start:end]


def header_contract(path):
    text = read(path)
    methods = set(re.findall(r"Q_INVOKABLE\s+[\w:<>*&,\s]+?\b(\w+)\s*\(", text))
    slots = section(text, "public slots:", ["\nsignals:", "\nprivate:", "\n};"])
    methods |= set(re.findall(r"\b(\w+)\s*\(", slots))
    properties = set()
    for match in re.finditer(r"Q_PROPERTY\(([^)]*)\)", text):
        body = match.group(1).strip()
        name = re.match(r"[\w:<>*&\s]+?\b(\w+)\s+(?:READ|MEMBER|CONSTANT|WRITE)", body)
        if name:
            properties.add(name.group(1))
    signals = set()
    signal_block = section(text, "signals:", ["\nprivate:", "\nprotected:", "\n};"])
    signals |= set(re.findall(r"void\s+(\w+)\s*\(", signal_block))
    signals |= set(re.findall(r"NOTIFY\s+(\w+)", text))
    return methods, properties, signals


def qml_files():
    return sorted(glob.glob(os.path.join(ROOT, "qml", "*.qml")))


def qml_usage(obj):
    calls, props = {}, {}
    for path in qml_files():
        text = read(path)
        name = os.path.basename(path)
        for found in re.finditer(r"\b" + obj + r"\.(\w+)", text):
            member = found.group(1)
            after = text[found.end():found.end() + 3].lstrip()
            target = calls if after.startswith("(") else props
            target.setdefault(member, set()).add(name)
    return calls, props


def connections_handlers(obj):
    handlers = {}
    for path in qml_files():
        lines = read(path).split("\n")
        name = os.path.basename(path)
        depth = 0
        in_target = False
        for line in lines:
            stripped = line.strip()
            if depth == 0 and "Connections" in stripped and "{" in stripped:
                depth = line.count("{") - line.count("}")
                in_target = False
                continue
            if depth > 0:
                if re.search(r"target:\s*" + obj + r"\b", stripped):
                    in_target = True
                match = re.search(r"function\s+(on\w+)\s*\(", stripped)
                if in_target and match:
                    handlers.setdefault(match.group(1), set()).add(name)
                depth += line.count("{") - line.count("}")
    return handlers


def main():
    classes = [
        ("app", os.path.join(ROOT, "src", "core", "AppController.h")),
        ("store", os.path.join(ROOT, "src", "core", "MailStore.h")),
    ]
    failures = 0
    for obj, header in classes:
        methods, properties, signals = header_contract(header)
        calls, props = qml_usage(obj)
        for member in sorted(calls):
            if member not in methods:
                print(f"[qml-api] 缺少函数 {obj}.{member}()（{ '、'.join(sorted(calls[member])) }）")
                failures += 1
        for member in sorted(props):
            if member not in properties and member not in methods:
                print(f"[qml-api] 缺少属性 {obj}.{member}（{ '、'.join(sorted(props[member])) }）")
                failures += 1
        handlers = connections_handlers(obj)
        for handler in sorted(handlers):
            # Qt 把信号名首字母大写加 on 前缀：fooChanged -> onFooChanged
            signal_name = handler[2].lower() + handler[3:]
            if signal_name not in signals:
                print(f"[qml-api] 未知信号处理器 {handler}（信号 {signal_name} 未在 {obj} 中声明，{ '、'.join(sorted(handlers[handler])) }）")
                failures += 1
        print(f"[qml-api] {obj}: {len(calls)} 个函数调用、{len(props)} 个属性、{len(handlers)} 个信号处理器")
    if failures:
        print(f"[qml-api] FAIL（{failures} 项契约不匹配）")
        return 1
    print("[qml-api] PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
