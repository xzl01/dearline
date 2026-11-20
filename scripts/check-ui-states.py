#!/usr/bin/env python3
"""把全部界面状态各渲染一次，检查退出码与 QML 运行时警告。

QML 的 TypeError / "is not a function" / 绑定警告不会让程序失败，
只会在 stderr 里闪一下；这个脚本把它们变成可失败的测试。

用法: scripts/check-ui-states.py /path/to/dearline
"""

import os
import subprocess
import sys
import tempfile

STATES = [
    "main", "todo", "todo-dialog", "accounts", "account-dialog", "mail-settings",
    "confirm-trash", "compose", "compose-warning", "compose-attachment", "settings",
    "agent", "reply", "search", "threaded", "labels", "source", "draft",
]

BAD = ("warning", "error", "typeerror", "is not a function")


def main():
    binary = sys.argv[1] if len(sys.argv) > 1 else os.path.join("build", "dearline")
    if not os.path.exists(binary):
        print(f"[ui-states] 找不到可执行文件: {binary}")
        return 2
    env = dict(os.environ)
    env.setdefault("QT_QPA_PLATFORM", "offscreen")
    env.setdefault("QT_QUICK_BACKEND", "software")
    failures = 0
    for state in STATES:
        with tempfile.TemporaryDirectory(prefix="dearline-uistate-") as data_dir:
            shot = os.path.join(data_dir, "shot.png")
            proc = subprocess.run(
                [binary, "--data-dir", data_dir, "--demo", "--size", "1750x899",
                 "--state", state, "--screenshot", shot, "--screenshot-delay", "1000",
                 "--no-agent"],
                env=env, capture_output=True, text=True, timeout=120)
            output = (proc.stdout or "") + (proc.stderr or "")
            problems = []
            if proc.returncode != 0:
                problems.append(f"退出码 {proc.returncode}")
            for line in output.splitlines():
                lowered = line.lower()
                # 截图路径里可能带 compose-warning 之类的字样，不算警告
                if ".png" in lowered or line.startswith("[trace]"):
                    continue
                if any(word in lowered for word in BAD):
                    problems.append(line.strip())
            if problems:
                failures += 1
                print(f"[ui-states] FAIL {state}")
                for problem in problems[:4]:
                    print(f"    {problem}")
            else:
                print(f"[ui-states] OK   {state}")
    if failures:
        print(f"[ui-states] FAIL（{failures} 个状态有问题）")
        return 1
    print(f"[ui-states] PASS（{len(STATES)} 个界面状态）")
    return 0


if __name__ == "__main__":
    sys.exit(main())
