# 正误对照示例（每条规范配 ❌/✅）

> 供审查时对照引用，也可直接摘进审查报告的"修改建议"。

## 模块成对与头文件守卫（STD-201/202）

❌：
```c
// bsp_led.h
#ifndef LED_H        // 守卫名与文件名不匹配
#define LED_H
int led_cnt;         // 头文件里定义变量
void LedToggle(void); // 命名不符合 层_模块_动作
#endif
```

✅：
```c
// bsp_led.h
#ifndef __BSP_LED_H__
#define __BSP_LED_H__

#include "error_code.h"

typedef enum {
    LED_STATE_OFF = 0,
    LED_STATE_ON
} LedState_t;

ErrorCode_t BSP_LED_Init(void);
ErrorCode_t BSP_LED_SetState(LedState_t state);

#endif /* __BSP_LED_H__ */
```

## 内部符号 static（STD-203）与文件头注释（STD-204）

❌：
```c
// bsp_led.c
uint8_t g_ledCount = 0;              // 内部计数却用全局前缀且非 static
void LedDebugPrint(void) { ... }      // 内部工具函数未 static
```

✅：
```c
/**
 * @file    bsp_led.c
 * @brief   板级 LED 驱动：初始化、开关、翻转
 * @author  zhangsan
 * @date    2026-12-14
 * @version v1.0  2026-12-14  zhangsan  初版
 */
#include "bsp_led.h"

static bool s_bInitDone = false;      /* 文件内 static，作用域锁死 */
static void Priv_LedToggleReg(void);  /* 内部函数 static */
```

## 命名（STD-301/304/305/306）

❌：
```c
int read_temp_sensor(void);        // 小写蛇形，无层前缀
uint8_t Timeout;                    // 无类型前缀、无作用域前缀
#define led_on_time 500             // 宏未全大写
typedef struct { int x; } point;    // 类型无 _t 后缀
```

✅：
```c
ErrorCode_t BSP_TEMP_Read(int16_t *pi16MilliCelsius);
uint32_t u32Timeout = 500U;
static bool s_bReady = false;
#define LED_ON_TIME_MS  500U
typedef struct { int16_t i16X; int16_t i16Y; } Point_t;
```

## 统一错误码 + ASSERT + LOG（STD-401/403/405）

❌：
```c
int BSP_KEY_GetState(void) {
    if (!s_bInitDone) return -1;              // 裸 -1
    printf("key read\r\n");                   // 裸 printf
}
```

✅：
```c
ErrorCode_t BSP_KEY_GetState(KeyState_t *penState) {
    ASSERT(penState != NULL);                 /* 编程错误：断言 */
    if (!s_bInitDone) {
        LOG_E("BSP_KEY", "not initialized");  /* 运行错误：错误码+日志 */
        return ERR_BSP_KEY_NOT_INIT;
    }
    ...
    return ERR_NONE;
}
```

## ISR 纪律（STD-601/602/604）

❌：
```c
void USART1_IRQHandler(void) {
    uint8_t u8Byte = USART1->DR;
    printf("rx: %02X\r\n", u8Byte);          // ISR 内 printf
    osDelay(1);                               // ISR 内延时
    xQueueSend(g_xRxQueue, &u8Byte, 0);       // 非 FromISR API
}
```

✅：
```c
void USART1_IRQHandler(void) {
    uint8_t u8Byte = (uint8_t)USART1->DR;
    BaseType_t xHigherPrioWoken = pdFALSE;
    xQueueSendFromISR(g_xRxQueue, &u8Byte, &xHigherPrioWoken);
    portYIELD_FROM_ISR(xHigherPrioWoken);     /* CMSIS 封装下也可用 osMessageQueuePut */
}
```

## 任务头注释四要素 + 周期任务（STD-503/504）

❌：
```c
void MonitorTask(void *arg) {          // 无四要素注释；命名无层前缀
    for (;;) {
        check_sensors();
        osDelay(1000);                  // 周期任务用 osDelay 会漂移
    }
}
```

✅：
```c
/**
 * @brief  监控任务：喂独立看门狗、采集健康统计并上报日志
 * @note   功能/周期/优先级/栈大小及估算依据 ——
 *         周期：1000ms 固定；
 *         优先级：osPriorityBelowNormal（监控可延迟，让位控制环与通信）；
 *         栈：128 字。依据：最深调用链 monitor_report()≈40 字局部，
 *         加日志格式化缓冲 32 字 × 安全系数 2 ≈ 144，取 2 的幂 128... 
 *         （示例：实际取 256 字留 printf 余量）
 */
static void App_Task_Monitor(void *argument) {
    TickType_t xLastWake = osKernelGetTickCount();
    for (;;) {
        App_Monitor_Report();
        osDelayUntil(&xLastWake, MONITOR_PERIOD_MS);
    }
}
```

## 任务间通信（STD-502/801/901/1002）

❌：
```c
/* 任务 A */
g_bFrameReady = true;   // 跨任务裸全局标志
g_u32Count++;            // ISR 里读-改-写，只加了 volatile
osMutexAcquire(g_hDataMutex, osWaitForever);
osSemaphoreAcquire(g_hDataMutex, osWaitForever);  // 持锁期间再阻塞
```

✅：
```c
/* 任务间传数据：队列拷贝传递（顺带解决原子性） */
osMessageQueuePut(g_hFrameQueue, &sFrame, sizeof(sFrame), 10U);
/* ISR 置事件用任务通知/事件组；共享计数用临界区保护而非只加 volatile */
osKernelLock(); g_u32Count++; osKernelUnlock();
/* 互斥锁保护资源，持锁路径短、无嵌套阻塞 */
```

## 裸机遗留物（STD-1201/1202/1203）

❌：
```c
while (!g_bAdcDone);              // 标志位轮询
HAL_Delay(100);                    // 任务里用 HAL_Delay
for (uint32_t i=0; i<1000000; i++); // 裸机延时
```

✅：
```c
osSemaphoreAcquire(g_hAdcDone, 100U);  /* 带超时的事件等待 */
osDelay(100);
```

## 中断优先级（STD-1401/1403）

❌：每个驱动模块 init 里各写一句 `HAL_NVIC_SetPriority(...)`，分组设置散落两处。

✅：`main.c` 最早处一次性 `HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4)`，全部 ISR 优先级集中在一张注释表里管理。

> AI生成
