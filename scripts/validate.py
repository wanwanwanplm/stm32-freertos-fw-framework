#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
validate.py —— STM32+FreeRTOS(CMSIS-RTOS v2) 工程规范化确定性检查
对照 references/standard.md 第 15 节检查项总表执行，只做"零误报底线"的硬规范检查。
语义类软规范（栈估算依据、volatile 原子性、锁粒度等）由 review-checklist.md 人工判读。

用法:
    python validate.py <工程路径> [--json out.json] [--roots "App,BSP"] [--quiet]

退出码: 0=无问题  1=发现问题  2=用法/环境错误
"""

import argparse
import fnmatch
import json
import re
import sys
from pathlib import Path

# ---------------------------------------------------------------- 常量定义

LEVEL_ORDER = {"HIGH": 0, "MEDIUM": 1, "LOW": 2}

# 默认扫描根：存在分层目录则只扫分层，否则回退到 Core 用户代码区
LAYER_DIRS = ["App", "BSP", "Middleware", "Config"]
FALLBACK_DIRS = ["Core/Src", "Core/Inc"]

# 排除目录（CubeMX 生成物 / 构建 / VCS）
EXCLUDE_DIRS = [
    "Drivers", "Middlewares", "MDK-ARM", "MDK_ARM", "keil", "Keil",
    "Doc", "Documentation", ".git", ".svn", ".vscode", ".idea",
    "build", "Build", "Objects", "Listings", "DebugConfig",
]

# 排除文件模式（启动文件/系统文件/CubeMX it 与 msp 的系统部分仍会按 ISR 规则检查，
# 仅排除命名检查等不适用项）
SYS_FILE_PATTERNS = ["startup_*.s", "system_stm32*.c", "main.h"]

# HAL 回调 / 中断服务函数（视同 ISR 上下文，STD-601/602/604）
ISR_FUNC_RE = re.compile(
    r"^\s*(?:void|static\s+void)\s+"
    r"((?:HAL_\w*Callback)|(\w+_IRQHandler))\s*\(", re.M
)

# ISR 内禁止的调用（STD-601/404）
ISR_FORBIDDEN = [
    ("printf", re.compile(r"\b(?:printf|sprintf|snprintf|fprintf|vprintf)\s*\(")),
    ("LOG 宏", re.compile(r"\bLOG_[EWID]\s*\(")),
    ("osDelay", re.compile(r"\bosDelay\s*\(")),
    ("vTaskDelay", re.compile(r"\bvTaskDelay(?:Until)?\s*\(")),
    ("HAL_Delay", re.compile(r"\bHAL_Delay\s*\(")),
    ("osMutexAcquire", re.compile(r"\bosMutexAcquire\s*\(")),
    ("osSemaphoreAcquire", re.compile(r"\bosSemaphoreAcquire\s*\(")),
]

# ISR 内禁止的非 FromISR 原生 API（STD-602）
ISR_NON_FROMISR = [
    ("xQueueSend", re.compile(r"\bxQueueSend\s*\(")),
    ("xQueueReceive", re.compile(r"\bxQueueReceive\s*\(")),
    ("xSemaphoreTake", re.compile(r"\bxSemaphoreTake\s*\(")),
    ("xSemaphoreGive", re.compile(r"\bxSemaphoreGive\s*\(")),
    ("xTaskNotify", re.compile(r"\bxTaskNotify\s*\(")),
    ("xTaskNotifyGive", re.compile(r"\bxTaskNotifyGive\s*\(")),
]

# 阻塞/让出调用（用于 while(1) 忙等判定，STD-1201）
BLOCKING_CALL_RE = re.compile(
    r"\b(?:osDelay|osDelayUntil|vTaskDelay|vTaskDelayUntil|osMessageQueueGet|"
    r"osSemaphoreAcquire|osEventFlagsWait|osThreadFlagsWait|osThreadYield|"
    r"osThreadExit|osMutexAcquire|xQueueReceive|xQueueReceiveFromISR|"
    r"xSemaphoreTake|ulTaskNotifyTake|osKernelStart)\s*\("
)

# 任务创建 API（只允许 App 层，STD-102/501）
TASK_CREATE_RE = re.compile(
    r"\b(?:osThreadNew\s*\(|xTaskCreate\s*\(|xTaskCreateStatic\s*\(|"
    r"xTaskCreateRestricted\s*\()"
)

# printf 族（STD-1301，业务代码禁止；定义日志宏/重定向的文件除外）
PRINTF_RE = re.compile(r"\b(?:printf|sprintf|snprintf|fprintf|vprintf)\s*\(")

# 函数定义提取（非 static 判定用，STD-301/303）
FUNC_DEF_RE = re.compile(
    r"(?m)^([A-Za-z_][A-Za-z0-9_ \t\*]*?)\b([A-Za-z_]\w*)[ \t]*\(([^;{]*)\)\s*\{"
)

# C 关键字：不是函数名
C_KEYWORDS = {"if", "while", "for", "switch", "do", "else", "return", "sizeof"}

# 非 static 函数命名白名单（STD-303）
FUNC_NAMING_WHITELIST = [
    r"^main$", r"^Error_Handler$", r"^SystemClock_Config$",
    r"^MX_\w+_Init$", r"^HAL_\w+$", r"^\w+_IRQHandler$", r"^\w+_Callback$",
    r"^os\w+$", r"^v\w+$", r"^x\w+$", r"^__\w+$", r"^(led|usart|uart)\w*$",
]
FUNC_NAMING_EXPECT = re.compile(r"^[A-Z][A-Za-z0-9]*(?:_[A-Z][A-Za-z0-9]*){2,}$")

# 头文件守卫（STD-202）
GUARD_RE = re.compile(r"#\s*(?:ifndef|if\s+!defined)\s*[({]?\s*([A-Za-z_]\w*)")

# include 提取（引号包含，STD-101）
INCLUDE_RE = re.compile(r'#\s*include\s*"([^"]+)"')

# 任务函数（四要素注释浅检，STD-503）：App 层 App_Task_* 且主体含死循环
TASK_BODY_RE = re.compile(r"\b(?:while\s*\(\s*(?:1|true|TRUE)\s*\)|for\s*\(\s*;\s*;\s*\))")

# 任务注释四要素关键词
TASK_COMMENT_KEYWORDS = ["功能", "周期", "优先级", "栈"]


# ---------------------------------------------------------------- 工具函数

def read_text(path: Path) -> str:
    """读文件文本：优先 UTF-8，回退 GBK，再回退 latin-1（Keil 老工程可能 GB2312）"""
    data = path.read_bytes()
    for enc in ("utf-8", "gbk", "latin-1"):
        try:
            return data.decode(enc)
        except (UnicodeDecodeError, ValueError):
            continue
    return data.decode("utf-8", errors="ignore")


def strip_comments_strings(text: str) -> str:
    """去掉注释与字符串/字符字面量，降低误报"""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            while i < n and text[i] != "\n":
                i += 1
        elif c == "/" and nxt == "*":
            i += 2
            while i + 1 < n and not (text[i] == "*" and text[i + 1] == "/"):
                i += 1
            i += 2
        elif c == '"' or c == "'":
            quote = c
            i += 1
            while i < n:
                if text[i] == "\\":
                    i += 2
                    continue
                if text[i] == quote:
                    i += 1
                    break
                i += 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def extract_block(text: str, start: int) -> str:
    """从 start（已指向 '{'）提取配对大括号块（含括号）"""
    depth = 0
    for j in range(start, len(text)):
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
            if depth == 0:
                return text[start:j + 1]
    return text[start:]


def line_of(text: str, pos: int) -> int:
    return text.count("\n", 0, pos) + 1


def rel(path: Path, project: Path) -> str:
    try:
        return path.relative_to(project).as_posix()
    except ValueError:
        return str(path)


# ---------------------------------------------------------------- 扫描上下文

class Project:
    def __init__(self, root: Path, roots_override=None):
        self.root = root
        self.issues = []
        if roots_override:
            self.scan_roots = [root / r.strip() for r in roots_override.split(",")]
        else:
            # 分层目录与 Core 用户代码区并存时都要扫（CubeMX 工程典型形态）
            layers = [root / d for d in LAYER_DIRS if (root / d).is_dir()]
            fallback = [root / d for d in FALLBACK_DIRS if (root / d).is_dir()]
            self.scan_roots = layers + fallback if (layers and fallback) else (layers or fallback or [root])

    def c_files(self):
        for r in self.scan_roots:
            for f in sorted(r.rglob("*.c")):
                if not self._excluded(f):
                    yield f

    def h_files(self):
        for r in self.scan_roots:
            for f in sorted(r.rglob("*.h")):
                if not self._excluded(f):
                    yield f

    def _excluded(self, f: Path) -> bool:
        parts = set(f.relative_to(self.root).parts)
        if parts & set(EXCLUDE_DIRS):
            return True
        for pat in SYS_FILE_PATTERNS:
            if fnmatch.fnmatch(f.name, pat):
                return True
        return False

    def dir_flags(self, f: Path):
        """返回文件所在层标记"""
        relparts = f.relative_to(self.root).parts
        return {
            "is_app": bool(relparts and relparts[0] == "App"),
            "is_bsp": bool(relparts and relparts[0] == "BSP"),
            "is_mw": bool(relparts and relparts[0] == "Middleware"),
        }

    def app_header_stems(self):
        stems = set()
        for r in self.scan_roots:
            for f in r.rglob("*.h"):
                if f.relative_to(self.root).parts[:1] == ("App",):
                    stems.add(f.stem.lower())
        return stems

    def add(self, level, check, path, line, msg, suggestion):
        self.issues.append({
            "level": level, "check": check, "file": rel(path, self.root),
            "line": line, "message": msg, "suggestion": suggestion,
        })


# ---------------------------------------------------------------- 检查器

def check_module_pairing(proj: Project):
    """STD-201：每个 xxx.c 应有同名 xxx.h（同名 .h 可在同目录或同目录 Inc/）
    排除 CubeMX 生成物：*_it.c / *_hal_msp.c 天然无同名头文件。"""
    h_stems = {f.stem.lower(): f for f in proj.h_files()}
    for cf in list(proj.c_files()):
        if cf.stem.lower().endswith(("_it", "_hal_msp")) or cf.stem.lower() == "main":
            continue
        if cf.stem.lower() not in h_stems:
            proj.add("MEDIUM", "MODULE_PAIRING", cf, 1,
                     "模块不成对：存在 %s 但找不到同名 .h" % cf.name,
                     "为该模块补一个同名头文件（如 %s.h），公共 API 声明全部放头文件（STD-201）" % cf.stem)


def check_header_guard(proj: Project):
    """STD-202：守卫必须 __<文件名大写>_H__ 且与文件名匹配"""
    for hf in proj.h_files():
        text = read_text(hf)
        m = GUARD_RE.search(text[:2000])
        expected = "__%s_H__" % hf.stem.upper()
        if not m:
            proj.add("MEDIUM", "HEADER_GUARD", hf, 1,
                     "头文件守卫缺失：%s 未找到 #ifndef 守卫" % hf.name,
                     "添加 #ifndef %s / #define %s ... #endif（STD-202）" % (expected, expected))
        elif m.group(1) != expected:
            proj.add("MEDIUM", "HEADER_GUARD", hf, line_of(text, m.start(1)),
                     "头文件守卫与文件名不匹配：守卫为 %s，期望 %s" % (m.group(1), expected),
                     "守卫名统一为 __<文件名大写>_H__（STD-202）")


def check_reverse_dep(proj: Project):
    """STD-101：BSP/Middleware 禁止 include App 层头文件"""
    app_stems = proj.app_header_stems()
    if not app_stems:
        return
    for cf in list(proj.c_files()) + list(proj.h_files()):
        flags = proj.dir_flags(cf)
        if not (flags["is_bsp"] or flags["is_mw"]):
            continue
        text = read_text(cf)
        for m in INCLUDE_RE.finditer(text):
            inc_stem = Path(m.group(1)).stem.lower()
            if inc_stem in app_stems:
                proj.add("HIGH", "REVERSE_DEP", cf, line_of(text, m.start()),
                         '反向依赖：%s include 了 App 层头文件 "%s"' % (flags.get("is_bsp") and "BSP" or "Middleware", m.group(1)),
                         "分层只向下依赖：把共用内容下沉到 Middleware/Config，或改由 App 层调用（STD-101）")


def check_task_outside_app(proj: Project):
    """STD-102/501：任务只能在 App 层创建"""
    for cf in list(proj.c_files()):
        flags = proj.dir_flags(cf)
        if flags["is_app"]:
            continue
        text = read_text(cf)
        for m in TASK_CREATE_RE.finditer(text):
            proj.add("HIGH", "TASK_OUTSIDE_APP", cf, line_of(text, m.start()),
                     "任务创建越界：%s 层出现 %s（任务只允许在 App 层创建）" % (
                         "BSP" if flags["is_bsp"] else ("Middleware" if flags["is_mw"] else "非 App"), m.group(0).split("(")[0].strip()),
                     "驱动/中间件只提供 API；把 osThreadNew 移到 App 层任务创建函数中（STD-102/501）")


def _iter_isr_funcs(clean: str):
    for m in ISR_FUNC_RE.finditer(clean):
        brace = clean.find("{", m.end())
        if brace == -1:
            continue
        body = extract_block(clean, brace)
        yield m, body


def isr_body_ranges(clean: str):
    """返回 ISR/HAL 回调函数体在文本中的字符区间列表（含首尾）"""
    ranges = []
    for m in ISR_FUNC_RE.finditer(clean):
        brace = clean.find("{", m.end())
        if brace == -1:
            continue
        body = extract_block(clean, brace)
        if body:
            ranges.append((brace, brace + len(body)))
    return ranges


def in_isr(pos: int, ranges) -> bool:
    return any(s <= pos < e for s, e in ranges)


def check_isr_rules(proj: Project):
    """STD-601/602/604：ISR 与 HAL 回调内禁阻塞/printf/非 FromISR"""
    for cf in list(proj.c_files()):
        text = strip_comments_strings(read_text(cf))
        for m, body in _iter_isr_funcs(text):
            fname = m.group(1) or m.group(2)
            base_line = line_of(text, m.start())
            for label, pat in ISR_FORBIDDEN:
                for fm in pat.finditer(body):
                    proj.add("HIGH", "ISR_BLOCKING", cf, base_line + body[:fm.start()].count("\n"),
                             "ISR 内禁止调用（%s 中出现 %s）：阻塞/打印会拖垮实时性甚至损坏调度器" % (fname, label),
                             "ISR 只搬数据+发队列/事件；打印与延时交给任务处理（STD-601/404）")
            for label, pat in ISR_NON_FROMISR:
                for fm in pat.finditer(body):
                    proj.add("HIGH", "ISR_NON_FROMISR", cf, base_line + body[:fm.start()].count("\n"),
                             "ISR 中使用了非 FromISR 版 API：%s（%s）" % (label, fname),
                     "改用 xQueueSendFromISR 等带 ISR 保护版本，并处理 xHigherPriorityTaskWoken（STD-602）")


def check_busy_loop(proj: Project):
    """STD-1201：无阻塞调用的 while(1)/for(;;) 空转"""
    for cf in list(proj.c_files()):
        text = strip_comments_strings(read_text(cf))
        for m in FUNC_DEF_RE.finditer(text):
            fname = m.group(2)
            if fname in C_KEYWORDS:
                continue
            brace = text.find("{", m.end() - 1)
            if brace == -1:
                continue
            body = extract_block(text, brace)
            loop_m = TASK_BODY_RE.search(body)
            if not loop_m:
                continue
            if fname == "Error_Handler":
                continue  # 允许：错误处理死循环
            if BLOCKING_CALL_RE.search(body[loop_m.start():]):
                continue
            level = "LOW" if fname == "main" else "HIGH"
            note = "（main 中不可达死代码可忽略或改为注释）" if fname == "main" else "任务/循环空转烧 CPU 且可能饿死低优先级任务"
            proj.add(level, "BUSY_LOOP", cf, line_of(text, m.start()),
                     "无阻塞调用的死循环：%s() 内 while(1)/for(;;) 未让出 CPU %s" % (fname, note),
                     "周期等待用 osDelayUntil，事件等待用 osMessageQueueGet/osThreadFlagsWait（STD-1201）")


def check_hal_delay(proj: Project):
    """STD-1202：HAL_Delay 只允许在 main.c（初始化早期/Error_Handler）"""
    for cf in list(proj.c_files()):
        if cf.name.lower() == "main.c":
            continue
        text = strip_comments_strings(read_text(cf))
        for m in re.finditer(r"\bHAL_Delay\s*\(", text):
            proj.add("MEDIUM", "HAL_DELAY_MISUSE", cf, line_of(text, m.start()),
                     "业务代码中出现 HAL_Delay（%s）：阻塞式忙等，拖垮任务调度" % cf.name,
                     "任务内改 osDelay/osDelayUntil；确实只在初始化早期用则移入 main.c 并注释（STD-1202）")


def check_raw_printf(proj: Project):
    """STD-1301：业务代码禁止直接 printf 族（日志宏定义文件/重定向文件除外）"""
    for cf in list(proj.c_files()) + list(proj.h_files()):
        text = read_text(cf)
        if "#define LOG_" in text or "#define ASSERT" in text or "fputc" in text or "__io_putchar" in text:
            continue  # 日志宏定义点或 printf 重定向实现
        clean = strip_comments_strings(text)
        isr_ranges = isr_body_ranges(clean)  # ISR 内 printf 已由 ISR_BLOCKING 上报，不重复报
        for m in PRINTF_RE.finditer(clean):
            if in_isr(m.start(), isr_ranges):
                continue
            proj.add("MEDIUM", "RAW_PRINTF", cf, line_of(clean, m.start()),
                     "业务代码直接调用 printf 族（%s）：日志应走 LOG 宏并支持编译期裁剪" % m.group(0).split("(")[0],
                     "统一改用 LOG_E/W/I/D（Config/project_config.h），Release 可一刀切关闭（STD-1301）")


def check_unbounded_wait(proj: Project):
    """STD-1001：任务代码禁止 portMAX_DELAY 无界等待（CMSIS 下 osWaitForever 允许）"""
    for cf in list(proj.c_files()):
        text = strip_comments_strings(read_text(cf))
        for m in re.finditer(r"\bportMAX_DELAY\b", text):
            proj.add("MEDIUM", "UNBOUNDED_WAIT", cf, line_of(text, m.start()),
                     "出现 portMAX_DELAY 无界等待：等待来源断链时任务将永久卡死",
                     "改带超时等待并处理超时分支；CMSIS 封装下用 osWaitForever + 恢复注释（STD-1001）")


def check_func_naming(proj: Project):
    """STD-301/303：非 static 函数须符合 层_模块_动作（含白名单）"""
    for cf in list(proj.c_files()):
        text = strip_comments_strings(read_text(cf))
        for m in FUNC_DEF_RE.finditer(text):
            prefix = m.group(1)
            fname = m.group(2)
            if re.search(r"\bstatic\b", prefix):
                continue
            if fname in C_KEYWORDS:
                continue
            if any(re.match(p, fname) for p in FUNC_NAMING_WHITELIST):
                continue
            if FUNC_NAMING_EXPECT.match(fname):
                continue
            proj.add("MEDIUM", "FUNC_NAMING", cf, line_of(text, m.start()),
                     "函数命名不符合「层_模块_动作」：%s()" % fname,
                     "改为 BSP_模块_动作 / MW_模块_动作 / App_模块_动作 形式（STD-301）；"
                     "CubeMX/RTOS 回调属白名单不改")


def check_task_comment(proj: Project):
    """STD-503 浅检：App 层含死循环的 App_Task_* 函数，头注释须含 功能/周期/优先级/栈
    注意：本检查在原始文本上进行（要读注释块），去注释文本会导致永远找不到注释。"""
    for cf in list(proj.c_files()):
        flags = proj.dir_flags(cf)
        if not flags["is_app"]:
            continue
        text = read_text(cf)
        for m in FUNC_DEF_RE.finditer(text):
            fname = m.group(2)
            if fname in C_KEYWORDS or not fname.startswith("App_Task_"):
                continue
            brace = text.find("{", m.end() - 1)
            if brace == -1:
                continue
            body = extract_block(text, brace)
            if not TASK_BODY_RE.search(body):
                continue  # 无死循环 → 创建函数而非任务主体
            # 向上找最近的注释块
            head = text[:m.start()]
            cm = re.search(r"/\*.*?\*/\s*$|//[^\n]*\n\s*$", head, re.S)
            comment = cm.group(0) if cm else ""
            if not comment:
                cm = re.search(r"/\*[^/]*$", head, re.S)
                comment = cm.group(0) if cm else ""
            missing = [k for k in TASK_COMMENT_KEYWORDS if k not in comment]
            if missing:
                proj.add("LOW", "TASK_COMMENT", cf, line_of(text, m.start()),
                         "任务 %s 头注释缺四要素关键词：%s" % (fname, "、".join(missing)),
                         "任务头注释写明 功能/周期/优先级/栈大小及估算依据（STD-503）")


def check_residue(proj: Project):
    """工程卫生：扫描目录内不应有 Python 字节码残留"""
    for r in proj.scan_roots:
        for f in r.rglob("*"):
            if f.suffix.lower() in (".pyc", ".pyo") and not proj._excluded(f):
                proj.add("LOW", "RESIDUE", f, 1,
                         "构建/调试残留文件：%s" % f.name,
                         "删除该残留文件，避免污染工程包")


# ---------------------------------------------------------------- 报告输出

def render_report(proj: Project, quiet=False):
    issues = sorted(proj.issues, key=lambda x: (LEVEL_ORDER.get(x["level"], 9), x["file"], x["line"]))
    n_high = sum(1 for i in issues if i["level"] == "HIGH")
    n_med = sum(1 for i in issues if i["level"] == "MEDIUM")
    n_low = sum(1 for i in issues if i["level"] == "LOW")

    if not quiet:
        print("=" * 72)
        print("STM32+FreeRTOS 工程规范化审查报告（validate.py 确定性检查）")
        print("扫描根：%s" % ", ".join(rel(p, proj.root) for p in proj.scan_roots))
        print("=" * 72)
        if not issues:
            print("✅ 未发现确定性规范问题。软规范请按 review-checklist.md 人工判读。")
            return issues, (0, 0, 0)
        for i in issues:
            icon = {"HIGH": "🔴", "MEDIUM": "🟡", "LOW": "🟢"}[i["level"]]
            print("%s [%s] %s:%d" % (icon, i["check"], i["file"], i["line"]))
            print("   问题：%s" % i["message"])
            print("   建议：%s" % i["suggestion"])
            print("-" * 72)
        print("统计：🔴 HIGH=%d  🟡 MEDIUM=%d  🟢 LOW=%d  （合计 %d）" % (n_high, n_med, n_low, len(issues)))
        print("注：脚本只覆盖硬规范；栈估算、volatile 原子性、锁粒度等请按 review-checklist.md 继续人工判读。")
    return issues, (n_high, n_med, n_low)


def main():
    ap = argparse.ArgumentParser(description="STM32+FreeRTOS 工程规范化确定性检查")
    ap.add_argument("project", help="工程根目录")
    ap.add_argument("--json", dest="json_out", help="同时输出 JSON 结果到指定文件")
    ap.add_argument("--roots", help="覆盖默认扫描根（逗号分隔，相对工程根）")
    ap.add_argument("--quiet", action="store_true", help="只输出统计不打印明细")
    args = ap.parse_args()

    root = Path(args.project).resolve()
    if not root.is_dir():
        print("错误：工程路径不存在或不是目录：%s" % root, file=sys.stderr)
        sys.exit(2)

    proj = Project(root, roots_override=args.roots)
    check_module_pairing(proj)
    check_header_guard(proj)
    check_reverse_dep(proj)
    check_task_outside_app(proj)
    check_isr_rules(proj)
    check_busy_loop(proj)
    check_hal_delay(proj)
    check_raw_printf(proj)
    check_unbounded_wait(proj)
    check_func_naming(proj)
    check_task_comment(proj)
    check_residue(proj)

    issues, counts = render_report(proj, quiet=args.quiet)

    if args.json_out:
        Path(args.json_out).write_text(
            json.dumps({"scan_roots": [p.name for p in proj.scan_roots],
                        "counts": {"HIGH": counts[0], "MEDIUM": counts[1], "LOW": counts[2]},
                        "issues": issues}, ensure_ascii=False, indent=2),
            encoding="utf-8")
        print("JSON 已写入：%s" % args.json_out)

    sys.exit(1 if issues else 0)


if __name__ == "__main__":
    main()
