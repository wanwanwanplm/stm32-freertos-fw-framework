# STM32 + FreeRTOS（CMSIS-RTOS v2）嵌入式编码规范

> 本文件是本技能的**唯一规范事实来源**。SKILL.md、代码模板、审查清单均引用本文件的条目编号。
> 适用平台：STM32（F1/F4/G4）+ CubeMX 生成 + Keil MDK + FreeRTOS（CMSIS-RTOS v2 封装）。
> 条目编号规则：STD-<节号><序号>。标注【脚本】的条目由 `validate.py` 确定性检查；其余为人工/LLM 判读项（见 review-checklist.md）。

## 目录

1. 分层架构规范
2. 模块规范
3. 命名规范
4. 错误处理与日志规范
5. 任务与驱动隔离规范
6. ISR 与 RTOS 交互规范
7. 栈与溢出防线
8. 共享数据与原子性
9. 同步原语选择
10. 阻塞调用纪律
11. 头文件自包含
12. 裸机遗留物禁令
13. printf 重定向纪律
14. 中断优先级分组
15. 脚本可判定检查项总表

---

## 1. 分层架构规范

| 层 | 目录 | 职责 | 允许调用 |
|---|---|---|---|
| App | `App/` | 任务创建、任务调度、业务逻辑编排 | BSP、Middleware、Config |
| Middleware | `Middleware/` | 与具体外设无关的中间件（协议栈、文件系统、算法） | Config |
| BSP | `BSP/` | 板级驱动（LED/按键/传感器），封装 HAL | HAL、Config |
| Config | `Config/` | 全局错误码、日志宏、项目级配置 | 无 |

- **STD-101【脚本】** 依赖只能向下：BSP/Middleware **禁止** include App 层头文件（反向依赖）。
- **STD-102【脚本】** 任务只在 App 层创建：BSP/Middleware 层禁止出现 `osThreadNew` / `xTaskCreate` / `xTaskCreateStatic`。
- **STD-103** CubeMX 生成的 `Core/` 保持原样（main.c、stm32xx_it.c、hal_msp），不在其中堆业务代码；业务入口统一从 `App_Task_InitAll` 开始。
- **STD-104** 模块代码放对应层：驱动语义放 BSP，协议/算法语义放 Middleware，禁止在 App 直接写寄存器操作。

## 2. 模块规范

- **STD-201【脚本】** 每个业务模块一对 `xxx.c` / `xxx.h`，同目录同名成对；缺一即为问题。
- **STD-202【脚本】** 头文件守卫必须为 `__<文件名大写>_H__`（如 `bsp_led.h` → `__BSP_LED_H__`），守卫名与文件名不一致即为问题。
- **STD-203** 头文件只暴露公共 API（函数声明、公共类型、公共宏）；内部变量与函数用 `static` 锁在 .c 内。
- **STD-204** 每个文件头有注释块，含四要素：功能、作者、创建日期、修改记录（改动者+日期+内容）。
- **STD-205** `.c` 中被同模块外引用的符号必须经由头文件声明，禁止在调用方用 `extern` 直接引符号。
- **STD-206** 头文件内禁止定义变量（`int x;` 式定义），只允许 `extern` 声明或 `static inline`。

## 3. 命名规范

- **STD-301【脚本·函数】** 非 static 函数命名 = `层_模块_动作`，各词首字母大写：`BSP_LED_Init()`、`App_Task_Monitor()`、`MW_Protocol_Parse()`。
- **STD-302** static 函数命名 = `模块_动作` 或 `Priv_动作`，可不含层前缀，但语义必须清晰。
- **STD-303【脚本·例外白名单】** 以下命名不受 STD-301 约束：`main`、`Error_Handler`、`SystemClock_Config`、`MX_*_Init`（CubeMX 生成）、`HAL_*` 回调、`*_IRQHandler`、`os*`/`v*`/`x*`（RTOS API）、`Assert*`。
- **STD-304** 变量命名 = `[作用域]_[类型][语义名]`：

  | 作用域前缀 | 含义 | 类型前缀 | 含义 |
  |---|---|---|---|
  | `g_` | 全局可见 | `u8/u16/u32/u64` | 无符号整型 |
  | `s_` | 文件内 static | `i8/i16/i32/i64` | 有符号整型 |
  | （无） | 局部变量 | `b` | bool |
  |  |  | `f` / `d` | float / double |
  |  |  | `en` | 枚举变量 |
  |  |  | `st` | 结构体变量 |
  |  |  | `h` | 句柄（osMessageQueueId_t 等 RTOS/外设句柄） |
  |  |  | `p` | 指针（置于类型前缀之后，如 `pu8Buf`） |

  例：`g_u8TxBuf[]`、`s_bInitDone`、`u32Timeout`、`g_stAppTaskCtx`、`gphCommQueue`、`g_pxDevList`。
- **STD-305** 宏与枚举常量全大写下划线：`LED_PIN_NUM`、`ERR_TIMEOUT`。
- **STD-306** 类型定义以 `_t` 结尾：`ErrorCode_t`、`LedState_t`；禁止 `typedef` 匿名结构体不命名。
- **STD-307** 禁止魔法数字：硬件寄存器位、超时值、队列深度等以宏/枚举定义并注明单位（ms/tick/Byte）。

## 4. 错误处理与日志规范

- **STD-401** 统一返回类型 `ErrorCode_t` 枚举（`Config/error_code.h` 定义），禁止裸 `0/-1`、禁止返回 int 混杂错误语义。
- **STD-402** `ERR_NONE = 0` 表示成功；各模块错误码带模块前缀：`ERR_BSP_LED_PARAM`。
- **STD-403** 错误分级处理：
  - **编程错误**（不该发生的参数/状态）→ `ASSERT(expr)` 断言（Debug 版挂起并打印位置，Release 版可裁剪为空）；
  - **运行错误**（可预期的失败：超时、设备忙）→ 返回错误码，调用方决定恢复策略。
- **STD-404** ISR 内**禁止** printf / LOG / 任何阻塞；ISR 只置标志或发队列/信号，把记录工作交给任务。
- **STD-405** 日志统一走 `LOG_E / LOG_W / LOG_I / LOG_D` 宏（带模块标签参数），级别由 `Config/project_config.h` 的 `PROJECT_LOG_LEVEL` 编译期裁剪；禁止业务代码直接 `printf`。
- **STD-406** 错误码必须被消费：调用后不检查返回值的 API 调用须显式 `(void)` 丢弃并注释原因。

## 5. 任务与驱动隔离规范

- **STD-501【脚本】** 任务只在 App 层创建（见 STD-102）；BSP/驱动不得创建任务、不得阻塞等待任务、不得在驱动内部 `osDelay`。
- **STD-502** 任务间通信只用 `osMessageQueue` / `osSemaphore` / `osMutex` / `osEventFlags` / `osThreadFlags`；**禁止跨任务裸读写全局变量**（ISR 与任务共享除外，见第 8 节）。
- **STD-503** 每个任务函数头注释必须写明四要素：**功能 / 周期 / 优先级 / 栈大小及估算依据**。【脚本·浅检】
- **STD-504** 周期任务用 `vTaskDelayUntil`（CMSIS 封装下用 `osDelayUntil`，若封装未提供则显式注释换算依据），保证固定采样周期不漂移；禁止在周期任务里用裸 `for` 延时。
- **STD-505** 事件驱动任务优先于轮询任务：能用队列/事件等待的不要用固定周期轮询。
- **STD-506** 优先级分配原则：按响应紧迫度单调分配，硬件实时相关（控制环）> 通信 > 监控/日志 > 空闲统计；同级任务不超过 2 个。
- **STD-507** 任务划分参考骨架（生成模式默认）：Init（一次性，自删除）、Ctrl（控制环，固定周期）、Comm（协议收发，事件驱动）、Monitor（看门狗喂狗/健康统计，1s）。

## 6. ISR 与 RTOS 交互规范

- **STD-601【脚本】** ISR 内禁止调用：`printf` 族、`osDelay`、`vTaskDelay`、`HAL_Delay`、`osMutexAcquire`、`osSemaphoreAcquire`（非 FromISR 语义的阻塞调用）。
- **STD-602【脚本】** ISR 内使用原生 FreeRTOS API 时必须是 `FromISR` 版本：`xQueueSend`（非 FromISR）在 ISR 上下文出现即为问题。
- **STD-603** ISR 内只做：搬数据、置事件/发队列（`osMessageQueuePut`、`osSemaphoreRelease`、`osThreadFlagsSet`、`FromISR` 系列）、清中断标志；复杂解析交给任务。
- **STD-604** HAL 回调（`HAL_UART_RxCpltCallback` 等）视同 ISR 上下文，同受 STD-601/602 约束。
- **STD-605** 需要了解 ISR 优先级与 RTOS 兼容性时：`configMAX_SYSCALL_INTERRUPT_PRIORITY` 之内的中断才允许调用 RTOS API；高于该值的中断只能置 volatile 标志。

## 7. 栈与溢出防线

- **STD-701** `FreeRTOSConfig.h` 中 `configCHECK_FOR_STACK_OVERFLOW` 必须 ≥ 2，并实现 `vApplicationStackOverflowHook`（记录任务名后安全停机）。
- **STD-702【脚本·浅检】** 任务栈大小必须给出估算依据（调用深度 × 局部变量 + 中断嵌套余量，一般 ≥ 最深调用链的 2 倍，再留 25% 余量），写进任务头注释（配合 STD-503）。
- **STD-703** 起步参考（100KB 级 RAM）：Ctrl 256 字、Comm 256 字、Monitor 128 字、Init 256 字、IDLE/TIMER 按默认；有 printf 浮点格式化的任务栈翻倍。
- **STD-704** 优先级 0 禁止给业务任务（保留给 IDLE 及最低后台任务）。

## 8. 共享数据与原子性

- **STD-801** ISR 与任务共享的变量必须 `volatile`；但 `volatile` **不等于原子**——读-改-写（如 `g_u32Count++`）必须用队列传递、关中断或任务通知保护，禁止只加 volatile 就认为安全。
- **STD-802** 宽于 CPU 字长的共享数据（u64、double、结构体）在任务与 ISR 间禁止直接共享，必须经队列拷贝传递。
- **STD-803** 多任务共享的缓冲区/设备上下文必须用互斥锁保护，锁粒度到模块级而非全局一把大锁。

## 9. 同步原语选择

- **STD-901** 保护共享资源用**互斥锁**（有优先级继承，防优先级反转）；任务间事件通知用**信号量**或**任务通知**；禁止互斥锁做同步、禁止信号量做互斥。
- **STD-902【脚本】** ISR 内禁止 `osMutexAcquire`（互斥锁不可用于 ISR，见 STD-601）。
- **STD-903** 获取互斥锁后路径必须短；禁止在持锁期间调用阻塞函数、禁止嵌套取多把锁（死锁）。
- **STD-904** 单一接收者的简单事件，优先用任务通知（`osThreadFlagsSet`/任务通知）代替信号量，开销最小。

## 10. 阻塞调用纪律

- **STD-1001【脚本】** 任务循环内禁止 `portMAX_DELAY` 无界等待；等待必须有超时并在超时分支处理异常（CMSIS 封装下 `osWaitForever` 允许，但队列/信号来源断链的超时恢复策略需在注释中说明）。
- **STD-1002** 队列发送必须处理"队列满"（丢弃+计数、覆盖最旧、或上报错误码），策略写入注释，禁止默默丢弃不计数。
- **STD-1003** 关中断时间 < 10µs，临界区用 `osKernelLock`/任务级挂起而非裸 `__disable_irq` 大范围关中断。

## 11. 头文件自包含

- **STD-1101** 每个 .h 自包含：自己 include 自己用到的头，使用者不需要"先 include A 才能编译 B"。
- **STD-1102** 验证方式：单独编译该 .h 所在的 .c（或包含一个只含该 .h 的空 .c）不报错。
- **STD-1103** include 顺序约定：本文件对应 .h → C 标准库 → 其他模块头 → HAL/RTOS 头，分组空行隔开。

## 12. 裸机遗留物禁令

- **STD-1201【脚本】** 业务代码禁止忙等：`while(1)` 空转循环（循环体内无 RTOS 阻塞调用/让出）即为问题。
- **STD-1202【脚本】** `HAL_Delay` 只允许出现在：`main.c` 的外设初始化早期、`Error_Handler`（死循环前 flushing）；出现在 BSP/Middleware/App 任务代码中即为问题。
- **STD-1203** 禁止用标志位轮询（`while(!flag);`）代替 RTOS 通知；跨上下文通知一律走队列/事件/任务通知。
- **STD-1204** 禁止裸 `while(1)` 当"暂停调试"遗留进正式代码。

## 13. printf 重定向纪律

- **STD-1301【脚本】** 业务代码禁止直接 `printf/sprintf/fprintf`；统一 LOG 宏（STD-405）。重定向实现文件（含 `fputc`/`__io_putchar` 定义）除外。
- **STD-1302** 使用 Microlib 时注意：浮点 `%f` 格式化行为受限且耗栈，日志中避免浮点打印或先转定点字符串。
- **STD-1303** 日志必须可整体关闭：`PROJECT_LOG_LEVEL` 编译期一刀切，Release 固件默认 `LOG_NONE` 或 `LOG_E`。

## 14. 中断优先级分组

- **STD-1401** 全工程只允许一处调用 `HAL_NVIC_SetPriorityGrouping`（main 最早处），各 ISR 优先级集中在一处声明（注释表格列出：IRQ、优先级、是否调用 RTOS API）。
- **STD-1402** 调用 RTOS API 的 ISR 优先级数值必须 ≥ `configMAX_SYSCALL_INTERRUPT_PRIORITY`（数值上不高于）。
- **STD-1403** 禁止在模块代码里散落 `HAL_NVIC_SetPriority`；NVIC 配置集中在 `Config/` 或 main 初始化段。

## 15. 脚本可判定检查项总表

`validate.py` 确定性检查与规范条目对应关系（供交叉核对）：

| 检查 ID | 内容 | 规范条目 | 级别 |
|---|---|---|---|
| REVERSE_DEP | BSP/Middleware include App 头文件 | STD-101 | HIGH |
| TASK_OUTSIDE_APP | 非 App 层出现 osThreadNew/xTaskCreate* | STD-102/501 | HIGH |
| MODULE_PAIRING | xxx.c 缺同名 xxx.h | STD-201 | MEDIUM |
| HEADER_GUARD | 守卫缺失或与文件名不匹配 | STD-202 | MEDIUM |
| ISR_BLOCKING | ISR/HAL 回调内 printf、osDelay、HAL_Delay、osMutexAcquire、osSemaphoreAcquire、vTaskDelay | STD-601/404/604 | HIGH |
| ISR_NON_FROMISR | ISR 内使用非 FromISR 的 xQueueSend 等 | STD-602 | HIGH |
| BUSY_LOOP | 任务/主循环内无阻塞调用的 while(1) | STD-1201 | HIGH |
| HAL_DELAY_MISUSE | BSP/Middleware/App 中出现 HAL_Delay | STD-1202 | MEDIUM |
| RAW_PRINTF | 业务代码直接 printf/sprintf（重定向文件除外） | STD-1301 | MEDIUM |
| UNBOUNDED_WAIT | 任务代码出现 portMAX_DELAY | STD-1001 | MEDIUM |
| FUNC_NAMING | 非 static 函数不符合 层_模块_动作（含白名单） | STD-301/303 | MEDIUM |
| TASK_COMMENT | App 层 Task 函数头注释缺 功能/周期/优先级/栈 关键词 | STD-503 | LOW |
| RESIDUE | 扫描目录内 .pyc/.pyo 残留 | 工程卫生 | LOW |

> 脚本只做"零误报底线"的确定性检查；语义类问题（栈依据是否充分、volatile 原子性、锁粒度、优先级分配合理性、自包含验证）按 `review-checklist.md` 由 LLM 逐项判读。

> AI生成
