---
name: stm32-freertos-fw-framework
description: 嵌入式工程规范化助手：为 STM32+FreeRTOS（CMSIS-RTOS v2 封装）+ CubeMX + Keil 工程生成规范化分层结构（BSP/Middleware/App/Config）与任务架构骨架代码模板，或审查现有工程的分层、模块、命名、错误处理、ISR 纪律、任务与驱动隔离是否规范。当用户要初始化/搭建 STM32+FreeRTOS 工程框架、规范已有工程代码结构、审查工程规范性，或说"帮我搭 STM32 工程框架""审查这个工程的规范""任务和驱动怎么隔离""代码命名不规范怎么改"时使用。不适用于生成寄存器级外设初始化代码、编写具体业务逻辑、或非 STM32 / 非 CMSIS-RTOS v2 平台。
name_cn: STM32+FreeRTOS 工程规范化助手
description_cn: 为 STM32+FreeRTOS（CMSIS-RTOS v2）+Keil 工程生成分层结构与任务架构模板（生成模式），或审查现有工程并输出"哪里不规范+怎么改"问题清单（审查模式，原工程只读）。
create_source: super-agent-skill-creator
---

# STM32 + FreeRTOS 工程规范化助手

面向 STM32（F1/F4/G4）+ CubeMX + Keil MDK + FreeRTOS（CMSIS-RTOS v2 封装）工程的两种工作模式。规范全文见 [references/standard.md](references/standard.md)（唯一事实来源，条目编号 STD-xxx）。

## 边界（停止条件）

- **审查模式对目标工程严格只读**：只生成问题清单，绝不修改/删除/重命名原工程任何文件。
- 不写寄存器级外设初始化、不写业务逻辑、不覆盖用户已有文件（生成模式遇同名文件一律跳过）。
- 非 STM32 或非 CMSIS-RTOS v2 / 原生 FreeRTOS 之外的平台：仅做通用规范提示，不输出模板。

## 模式一：生成模式（架构先行，但轻量、不阻塞）

输入：工程路径（必须已存在）；可选：项目名、作者、BSP 模块清单（如 LED,KEY）。

**第一步——判断输入类型**：
- **通用空架**（只给工程路径 + 模块清单）：直接跑 `scaffold.py` 生成分层骨架与模板，一步到位，不多问。
- **具体项目**（给了硬件拓扑 / 控制对象 / 控制算法 / 任务需求中任意两组）：先出一份精简架构，再生成对应框架。

**具体项目三步流程**（详规见 [references/architecture-design.md](references/architecture-design.md)）：

**1. 精简架构（一张表 + 两三句话，不写长文档）**：
- 分层模块清单：每模块一行「层 / 职责 / 关键公共 API」；
- 任务表：每任务一行「功能 / 周期 / 优先级 / 栈 / 通信对象」，优先级和栈各给一句简短理由即可，拿不准的用默认值并标「可调」，**不写大段估算依据**；
- 数据流：一句话点出「采样 → 计算 → 执行 → 上报」主链和关键队列；
- 通信协议：只有存在上位机 / 总线才写（一句帧结构 + CRC 方式），否则跳过。

**2. 直接生成，不设确认关卡**：除非任务划分或通信方式含糊到无法确定，否则不反问、直接按架构生成；所做的假设用代码注释标注一句即可，不逐条求用户确认。

**3. 落地**：
- `scaffold.py` 打底（幂等只新增不覆盖）→ 按任务表改写 `App/app_task.c|.h` 为多任务骨架、实例化 BSP / 中间件（PID/帧协议从 mw_pid.*、mw_protocol.* 拷贝）、项目参数集中 `Config/app_config.h`、精简架构写入工程根 `ARCHITECTURE.md`（一页以内）；
- `validate.py` 扫一遍：**硬伤清零即交付**，软规范问题不阻塞交付、随代码注释提示。

**核心原则：先跑起来再求完美**——用默认值先把能编译的框架给全，用户拿到后再按需精调，不追求每个参数一开始就有完整依据。默认值参考：优先级按 控制环>采样>通信>显示>监控 档位排，栈 Ctrl/Comm 256字、Ui 512字、Monitor 128字、采样 128字（含 printf/浮点格式化的任务翻倍），周期控制环 1ms、UI 20ms、监控 100ms、通信事件驱动 +100ms 超时。

**4. 交付**：复述 Keil 接入指引 + 架构专属接入点（CubeMX 配置项）+ 弃用模块处置建议 + 「可调」参数清单（一句话即可）。

**覆盖边界**：scaffold 刚生成的模板产物（未填业务）可改写升级；文件一旦出现用户业务代码即视为用户文件，只新增不覆盖；删除任何文件必须先经用户确认。

模板占位符（{{MODULE}}/{{PROJECT_NAME}}/{{AUTHOR}}/{{DATE}}）由脚本替换；用户无 Python 环境时按"手工降级"执行：读取 assets/templates/ 下模板，逐条向用户说明手工创建哪些文件、替换哪些占位符，语义与脚本一致。

## 模式二：审查模式（用户要"审查/查规范"）

输入：工程路径。**全程只读。**

1. **识别 FreeRTOS 封装**：工程含 `cmsis_os2.h` 引用或 `osThreadNew/osMessageQueue*` API → CMSIS-RTOS v2；仅 `xTaskCreate/xQueueSend` → 原生 FreeRTOS；识别不出 → **默认按 CMSIS-RTOS v2 审查**并在报告中注明假设。
2. **跑确定性检查**（零误报底线，覆盖 standard.md 第 15 节 13 项）：
   ```
   python scripts/validate.py <工程路径>
   ```
   退出码 0=干净、1=有问题、2=用法错误。默认扫描根：存在 App/BSP/Middleware/Config 分层则只扫分层，否则回退 `Core/Src`+`Core/Inc`（Drivers/Middlewares/MDK-ARM 等自动排除）。
3. **人工判读软规范**：按 [references/review-checklist.md](references/review-checklist.md) 的 A~G 七组清单逐项过，重点：跨任务裸全局变量、volatile 原子性、任务四要素注释可信度（栈估算依据）、互斥锁/信号量混用、osWaitForever 恢复策略。正误对照参考 [references/examples.md](references/examples.md)。
4. **合并输出**：脚本问题（级别照抄）+ 清单问题（按影响定级），每条含 文件/行号/规范条目编号/问题/改法（含代码示意，可摘自 examples.md）；末尾给统计（HIGH/MEDIUM/LOW 数量）+ Top 3 最该先改的问题。

## Gotchas（实施要点）

- Keil 老工程源码可能是 GB2312 编码，validate.py 已做 UTF-8→GBK 回退解码；如遇乱码以 GBK 解读。
- CubeMX 重新生成代码会覆盖 `Core/` 下的用户段，因此本技能把业务代码放独立分层目录，`Core/` 只留 `main.c` 调用 `App_Task_InitAll()`。
- `stm32*_it.c`、`*_hal_msp.c` 是 CubeMX 生成物：只按 ISR 规则检查其内容，不要求其函数命名改造。
- HAL 回调（如 `HAL_UART_RxCpltCallback`）视同 ISR 上下文：禁 printf/LOG/osDelay/非 FromISR API。
- validate.py 的 FUNC_NAMING 检查带白名单（`MX_*_Init`、`Error_Handler`、`HAL_*`、`*_IRQHandler`、`os*/v*/x*`）；报告如有疑似误报，先核对白名单再定论。
- 生成模式不写 Keil 工程文件（.uvprojx 为 XML 且格式敏感），分组/路径由用户按指引手动添加。
- 队列/任务句柄导出用 `g_` 前缀结构体（见 app_task.h），跨任务传数据一律走队列，禁止裸全局标志。
- 生成模式轻量原则：架构一页以内、优先级/栈给一句理由或默认值标「可调」即可，不写长文档、不设确认关卡；详细校核与栈估算属于审查模式与后续精调的活，不在生成阶段展开。
- 多任务项目的跨任务数据规约：点对点指令/设定走专用队列（消费端排空）；状态广播走共享状态队列（各消费者 drain-to-latest）；禁止为省事加锁共享可变结构体。
