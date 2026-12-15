# STM32+FreeRTOS 工程规范化助手

一个可安装、可复用的 **TeleAgent 技能（Skill）**，面向 STM32（F1/F4/G4）+ CubeMX + Keil MDK + FreeRTOS（CMSIS-RTOS v2 封装）的嵌入式工程师，解决「代码框架不规范」这一高频痛点。

## 功能

两个工作模式：

- **生成模式**：给一个工程路径（或具体项目描述），生成规范化的分层目录（BSP/Middleware/App/Config）与代码模板。给出具体项目（硬件拓扑 / 控制算法 / 任务需求）时，先出一份**精简架构**（分层模块清单 + 任务表 + 一句话数据流），再生成对应框架——不设确认关卡，用默认值先把能编译的框架给全，用户拿到后再精调。
- **审查模式**：给一个工程路径，对照规范逐项审查，输出问题清单（文件 / 行号 / 问题 / 改法 / 优先级），**全程只读**，绝不修改原工程。

## 目录结构

```
stm32-freertos-fw-framework/
├── SKILL.md                    # 技能说明 · 触发词 · 规则
├── scripts/
│   ├── scaffold.py             # 生成分层目录 + 拷贝代码模板
│   └── validate.py             # 13 项确定性规范检查
├── references/
│   ├── standard.md             # 规范总纲（唯一事实来源，STD-xxx 编号）
│   ├── review-checklist.md     # 人工审查清单（A~G 七组）
│   ├── architecture-design.md  # 精简架构设计方法论
│   └── examples.md             # 正误代码对照
└── assets/templates/           # 代码模板（BSP 驱动 / PID / 协议 / 任务骨架）
```

## 安装

1. 将本目录（`stm32-freertos-fw-framework`）打包为 zip。
2. 解压到 TeleAgent 技能目录：
   - Windows：`%USERPROFILE%\.config\teleai-super-agent\skills\`
   - macOS：`~/.config/teleai-super-agent/skills/`
3. 确认路径为 `skills\stm32-freertos-fw-framework\SKILL.md` 直接存在（**不要双层嵌套**，文件夹名与 `SKILL.md` 里的 `name` 一致）。
4. 重启 TeleAgent 桌面端。

## 使用

在 TeleAgent 输入框用 `@` 召唤本技能，例如：

- 「帮我搭一个 STM32+FreeRTOS 的数控电源工程框架」→ 生成模式（先出精简架构，再出框架）
- 「审查一下这个工程的规范性」→ 审查模式

## 规范要点（节选）

- **分层**：App / Middleware / BSP / Config 只向下依赖，禁止反向 include。
- **模块**：成对 `xxx.c/.h`，内部符号 `static`，头文件守卫 `__XXX_H__`。
- **命名**：函数 `层_模块_动作` 大写蛇形；变量 `g_`/`s_` + 类型前缀；宏全大写；类型 `_t` 后缀。
- **错误处理**：统一 `ErrorCode_t`，编程错误 `ASSERT`、运行错误返回码；日志走 `LOG_E/W/I/D` 宏；ISR 内禁 printf。
- **任务隔离**：任务只在 App 层创建，任务间通信用 `osMessageQueue`/`osSemaphore`/`osMutex`，ISR 只发信号。

完整规范见 `references/standard.md`。

## License

[MIT](LICENSE)
