#!/usr/bin/env python3
"""检查 QML 里调用的 C++ 接口是否真的存在（Q_INVOKABLE / public slots）。

QML 调用不存在的方法时不会编译报错，只会在运行时报
"TypeError: Property 'xxx' of object AppController is not a function"，
很容易在截图脚本被静默忽略。这个脚本把这类问题变成可失败的测试。

用法: scripts/check-qml-api.py [仓库根目录]
"""

import glob
import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def header_api(path):
    text = open(path, encoding="utf-8").read()
    api = set(re.findall(r"Q_INVOKABLE\s+[\w:<>*&\s]+?\b(\w+)\s*\(", text))
    slots = re.search(r"public slots:\s*(.*?)(?:\nsignals:|\nprivate:|\n\};)", text, re.S)
    if slots:
        for line in slots.group(1).split("\n"):
            match = re.search(r"\b(\w+)\s*\(", line)
            if match and not line.strip().startswith("//"):
                api.add(match.group(1))
    return api


def qml_calls(obj):
    calls = {}
    for path in glob.glob(os.path.join(ROOT, "qml", "*.qml")):
        text = open(path, encoding="utf-8").read()
        for name in re.findall(r"\b" + obj + r"\.(\w+)\s*\(", text):
            calls.setdefault(name, set()).add(os.path.basename(path))
    return calls


def main():
    checks = [
        ("app", header_api(os.path.join(ROOT, "src", "core", "AppController.h"))),
        ("store", header_api(os.path.join(ROOT, "src", "core", "MailStore.h"))),
    ]
    failures = 0
    for obj, api in checks:
        calls = qml_calls(obj)
        missing = sorted(name for name in calls if name not in api)
        print(f"[qml-api] {obj}: {len(calls)} 个调用，C++ 暴露 {len(api)} 个方法")
        for name in missing:
            files = "、".join(sorted(calls[name]))
            print(f"[qml-api] 缺少 C++ 接口: {obj}.{name}()（出现在 {files}）")
            failures += 1
    if failures:
        print(f"[qml-api] FAIL（{failures} 个调用没有对应实现）")
        return 1
    print("[qml-api] PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
