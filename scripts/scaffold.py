#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
scaffold.py —— 在既有 STM32+FreeRTOS(CMSIS-RTOS v2) 工程上叠加规范化分层结构与代码模板。

设计原则（重要）：
  1. 只新增、不覆盖：目标文件已存在一律跳过，绝不修改用户已有文件。
  2. 幂等：重复执行只会补齐缺失文件，已生成文件保持原样。
  3. 纯标准库：无第三方依赖、无网络访问、无删除操作。

用法:
    python scaffold.py <工程路径> [--name 项目名] [--author 作者] [--modules "LED,KEY"]

产出:
    App/    app_task.c/.h（任务架构骨架：Ctrl/Comm/Monitor + App_Task_InitAll）
    BSP/    bsp_<模块>.c/.h（每个 --modules 模块一对）
    Middleware/  （仅创建空目录，供协议栈/算法层使用）
    Config/ error_code.h、project_config.h
最后打印 Keil 接入指引。
"""

import argparse
import sys
from datetime import date
from pathlib import Path

SKILL_ROOT = Path(__file__).resolve().parent.parent
TEMPLATE_DIR = SKILL_ROOT / "assets" / "templates"

LAYER_DIRS = ["App", "BSP", "Middleware", "Config"]

# 模板 → 目标映射：dict(模板文件名, 目标相对路径或 callable(mod)->路径)
FIXED_TARGETS = {
    "app_task.c": "App/app_task.c",
    "app_task.h": "App/app_task.h",
    "error_code.h": "Config/error_code.h",
    "project_config.h": "Config/project_config.h",
}
MODULE_TARGETS = {
    "bsp_module.c": "BSP/bsp_{module_lower}.c",
    "bsp_module.h": "BSP/bsp_{module_lower}.h",
}


def fill(template: str, module: str = "", project_name: str = "", author: str = "") -> str:
    """模板占位符替换。MODULE 相关占位符仅 BSP 模板含；其余按空/默认值替换"""
    module = module.strip()
    mapping = {
        "{{MODULE}}": module.upper() if module else "",
        "{{MODULE_UPPER}}": module.upper() if module else "",
        "{{MODULE_LOWER}}": module.lower() if module else "",
        "{{PROJECT_NAME}}": project_name,
        "{{AUTHOR}}": author,
        "{{DATE}}": date.today().isoformat(),
    }
    out = template
    for k, v in mapping.items():
        out = out.replace(k, v)
    return out


def main():
    ap = argparse.ArgumentParser(description="STM32+FreeRTOS 分层结构生成（只新增不覆盖）")
    ap.add_argument("project", help="工程根目录（须已存在）")
    ap.add_argument("--name", help="项目名（默认取目录名）", default=None)
    ap.add_argument("--author", help="作者名（写入文件头注释）", default="TeleAgent")
    ap.add_argument("--modules", help="BSP 模块名清单，逗号分隔（如 LED,KEY,TEMP）", default="")
    args = ap.parse_args()

    root = Path(args.project).resolve()
    if not root.is_dir():
        print("错误：工程路径不存在或不是目录：%s" % root, file=sys.stderr)
        sys.exit(2)

    project_name = args.name or root.name
    modules = [m for m in (x.strip() for x in args.modules.split(",")) if m]
    for m in modules:
        if not m.isalnum() or not m.isascii():
            print("错误：模块名只允许英文字母数字（收到 %r）" % m, file=sys.stderr)
            sys.exit(2)

    if not TEMPLATE_DIR.is_dir():
        print("错误：模板目录缺失：%s" % TEMPLATE_DIR, file=sys.stderr)
        sys.exit(2)

    # CubeMX 工程探测（仅提示，不作为门槛）
    is_cubemx = (root / "Core" / "Src").is_dir() or (root / "MDK-ARM").is_dir()
    print("工程探测：%s" % ("CubeMX 工程（Core/MDK-ARM 结构确认）" if is_cubemx else "非典型 CubeMX 结构，仍按叠加模式继续"))

    created, skipped = [], []

    # 1. 分层目录
    for d in LAYER_DIRS:
        target = root / d
        if target.is_dir():
            skipped.append("%s/（目录已存在）" % d)
        else:
            target.mkdir(parents=True)
            created.append("%s/（目录）" % d)

    # 2. 固定模板
    for tpl_name, rel_target in FIXED_TARGETS.items():
        tpl = TEMPLATE_DIR / tpl_name
        target = root / rel_target
        if target.exists():
            skipped.append(rel_target)
            continue
        target.write_text(fill(tpl.read_text(encoding="utf-8"),
                               project_name=project_name, author=args.author), encoding="utf-8")
        created.append(rel_target)

    # 3. BSP 模块模板
    for mod in modules:
        for tpl_name, rel_fmt in MODULE_TARGETS.items():
            rel_target = rel_fmt.format(module_lower=mod.lower())
            tpl = TEMPLATE_DIR / tpl_name
            target = root / rel_target
            if target.exists():
                skipped.append(rel_target)
                continue
            target.write_text(fill(tpl.read_text(encoding="utf-8"),
                                   module=mod, project_name=project_name, author=args.author),
                              encoding="utf-8")
            created.append(rel_target)

    # 4. 报告
    print("=" * 72)
    print("生成完成：%s（项目名 %s，作者 %s）" % (root, project_name, args.author))
    print("-" * 72)
    if created:
        print("✅ 新建 %d 项：" % len(created))
        for c in created:
            print("   + %s" % c)
    if skipped:
        print("⏭️  跳过（已存在，未覆盖）%d 项：" % len(skipped))
        for s in skipped:
            print("   - %s" % s)
    print("-" * 72)
    print("Keil 接入指引（手动一次性操作）：")
    print("  1. MDK 中新建源码分组：App / BSP / Middleware / Config")
    print("  2. 把新增 .c 加入对应分组，Include Paths 追加这四个目录")
    print("  3. main 初始化尾部调用 App_Task_InitAll()（含 #include \"app_task.h\"）")
    print("  4. FreeRTOSConfig.h 检查 configCHECK_FOR_STACK_OVERFLOW >= 2（STD-701）")
    print("  5. 按 Config/project_config.h 调整日志级别：Release 建议 PROJECT_LOG_LEVEL_ERROR")
    print("  6. 生成后再跑一次审查：python validate.py <工程路径>")
    sys.exit(0)


if __name__ == "__main__":
    main()
