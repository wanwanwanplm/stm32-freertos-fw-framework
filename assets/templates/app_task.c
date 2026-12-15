/**
 * @file    app_task.c
 * @brief   App 层任务架构 —— 任务创建、队列创建、任务主体
 * @author  {{AUTHOR}}
 * @date    {{DATE}}
 * @version v1.0  {{DATE}}  {{AUTHOR}}  初版
 *
 * @note 任务架构骨架（standard.md STD-507）：
 *       - Ctrl    控制环：固定 10ms 周期，osDelayUntil 保证不漂移
 *       - Comm    通信收发：事件驱动，阻塞等队列（带超时+恢复注释）
 *       - Monitor 监控：喂看门狗/健康统计，固定 1000ms 周期
 *       所有任务头注释含四要素：功能/周期/优先级/栈大小及估算依据（STD-503）。
 *       本文件是唯一允许出现 osThreadNew 的位置（STD-501）。
 */
#include "app_task.h"

/* ============================== includes ============================== */
#include <stddef.h>
#include "cmsis_os2.h"
#include "project_config.h"

/* ============================== defines =============================== */
/* 优先级与周期按项目调整；调整后必须同步更新对应任务头注释（STD-503/506） */
#define APP_TASK_CTRL_PRIO          osPriorityHigh          /* 控制环最紧迫   */
#define APP_TASK_CTRL_PERIOD_MS     10U
#define APP_TASK_CTRL_STACK_WORDS   256U   /* 依据：控制算法调用链≈64字×2 + 余量25% */

#define APP_TASK_COMM_PRIO          osPriorityAboveNormal   /* 通信次之       */
#define APP_TASK_COMM_STACK_WORDS   256U   /* 依据：协议解析缓冲64字×2 + 日志余量   */
#define APP_TASK_COMM_QUEUE_DEPTH   16U    /* 依据：10ms 控制周期×0.5s 积压上限     */

#define APP_TASK_MONITOR_PRIO       osPriorityBelowNormal   /* 监控可延迟     */
#define APP_TASK_MONITOR_PERIOD_MS  1000U
#define APP_TASK_MONITOR_STACK_WORDS 128U  /* 依据：统计逻辑调用链≈32字×2 + 余量   */

#define APP_TASK_COMM_WAIT_MS       100U   /* 队列等待超时：断链时保活再试  */
#define APP_COMM_MSG_SIZE           64U    /* 单条通信消息大小（Byte） */

/* ============================= module vars ============================ */
AppTaskCtx_t g_stAppTaskCtx = { NULL, NULL, NULL, NULL, NULL };

static const osThreadAttr_t s_stCtrlAttr = {
    .name = "appCtrl", .priority = APP_TASK_CTRL_PRIO, .stack_size = APP_TASK_CTRL_STACK_WORDS * sizeof(uint32_t)
};
static const osThreadAttr_t s_stCommAttr = {
    .name = "appComm", .priority = APP_TASK_COMM_PRIO, .stack_size = APP_TASK_COMM_STACK_WORDS * sizeof(uint32_t)
};
static const osThreadAttr_t s_stMonitorAttr = {
    .name = "appMonitor", .priority = APP_TASK_MONITOR_PRIO, .stack_size = APP_TASK_MONITOR_STACK_WORDS * sizeof(uint32_t)
};
static const osMessageQueueAttr_t s_stCtrlQueueAttr = { .name = "qCtrl" };
static const osMessageQueueAttr_t s_stCommQueueAttr = { .name = "qComm" };

/* ============================ private API ============================= */
static void App_Task_Ctrl(void *argument);
static void App_Task_Comm(void *argument);
static void App_Task_Monitor(void *argument);

/**
 * @brief  控制环任务
 * @note   功能/周期/优先级/栈大小及估算依据 ——
 *         功能：执行业务控制算法（读传感器 → 计算 → 驱动输出）；
 *         周期：10ms 固定，osDelayUntil 防漂移（STD-504）；
 *         优先级：osPriorityHigh，高于通信/监控（STD-506）；
 *         栈：256 字。依据：控制算法最深调用链 ≈64 字局部变量 ×2 + 25% 余量。
 */
static void App_Task_Ctrl(void *argument)
{
    (void)argument;
    uint32_t u32LastWake = osKernelGetTickCount();

    for (;;) {
        /* TODO: 业务控制逻辑（调用 BSP/Middleware API，不写寄存器、不建任务） */
        /* 禁止：HAL_Delay、while(!flag); 轮询（STD-1202/1203） */
        App_Ctrl_Step();

        osDelayUntil(&u32LastWake, APP_TASK_CTRL_PERIOD_MS);
    }
}

/**
 * @brief  通信收发任务
 * @note   功能/周期/优先级/栈大小及估算依据 ——
 *         功能：事件驱动收发协议帧，解析后转发控制指令；
 *         周期：事件驱动（队列等待超时 100ms 兜底保活）；
 *         优先级：osPriorityAboveNormal；
 *         栈：256 字。依据：协议帧缓冲 64 字 ×2 + 日志格式化余量。
 */
static void App_Task_Comm(void *argument)
{
    (void)argument;
    uint8_t u8FrameBuf[APP_COMM_MSG_SIZE];

    for (;;) {
        osStatus_t st = osMessageQueueGet(g_stAppTaskCtx.gphCommQueue, u8FrameBuf,
                                          NULL, APP_TASK_COMM_WAIT_MS);
        if (st == osOK) {
            /* TODO: 协议解析（解析逻辑放 Middleware，本层只编排） */
            App_Comm_Dispatch(u8FrameBuf, sizeof(u8FrameBuf));
        } else if (st == osErrorTimeout) {
            /* 恢复策略：链路空闲，循环回去继续等即可（保活，无需上报） */
            LOG_D("APP_COMM", "queue idle");
        } else {
            LOG_E("APP_COMM", "queue get err %d", (int)st);
            osDelay(10U);   /* 异常退避，防止错误风暴刷屏 */
        }
    }
}

/**
 * @brief  监控任务
 * @note   功能/周期/优先级/栈大小及估算依据 ——
 *         功能：喂独立看门狗、采集运行统计（栈水位/队列积压）并上报；
 *         周期：1000ms 固定；
 *         优先级：osPriorityBelowNormal（监控允许延迟）；
 *         栈：128 字。依据：统计逻辑调用链 ≈32 字 ×2 + 25% 余量。
 */
static void App_Task_Monitor(void *argument)
{
    (void)argument;
    uint32_t u32LastWake = osKernelGetTickCount();

    for (;;) {
        /* TODO: HAL_IWDG_Refresh(); App_Monitor_Report(); */
        App_Monitor_Report();

        osDelayUntil(&u32LastWake, APP_TASK_MONITOR_PERIOD_MS);
    }
}

/* ============================ public API ============================== */

ErrorCode_t App_Task_InitAll(void)
{
    /* 队列先建（任务启动即可能使用） */
    g_stAppTaskCtx.gphCtrlQueue = osMessageQueueNew(APP_TASK_COMM_QUEUE_DEPTH,
                                                    sizeof(uint8_t), &s_stCtrlQueueAttr);
    g_stAppTaskCtx.gphCommQueue = osMessageQueueNew(APP_TASK_COMM_QUEUE_DEPTH,
                                                    APP_COMM_MSG_SIZE, &s_stCommQueueAttr);
    if ((g_stAppTaskCtx.gphCtrlQueue == NULL) || (g_stAppTaskCtx.gphCommQueue == NULL)) {
        LOG_E("APP_TASK", "queue create failed");
        return ERR_APP_TASK_RES;
    }

    g_stAppTaskCtx.gphCtrlTask    = osThreadNew(App_Task_Ctrl, NULL, &s_stCtrlAttr);
    g_stAppTaskCtx.gphCommTask    = osThreadNew(App_Task_Comm, NULL, &s_stCommAttr);
    g_stAppTaskCtx.gphMonitorTask = osThreadNew(App_Task_Monitor, NULL, &s_stMonitorAttr);

    if ((g_stAppTaskCtx.gphCtrlTask == NULL) ||
        (g_stAppTaskCtx.gphCommTask == NULL) ||
        (g_stAppTaskCtx.gphMonitorTask == NULL)) {
        LOG_E("APP_TASK", "task create failed");
        return ERR_APP_TASK_RES;
    }

    LOG_I("APP_TASK", "all tasks started");
    return ERR_NONE;
}

/* ============================== end of file =========================== */
