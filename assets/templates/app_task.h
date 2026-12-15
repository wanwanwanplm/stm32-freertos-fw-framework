/**
 * @file    app_task.h
 * @brief   App 层任务架构 —— 任务创建与句柄导出
 * @author  {{AUTHOR}}
 * @date    {{DATE}}
 * @version v1.0  {{DATE}}  {{AUTHOR}}  初版
 *
 * @note 规范要点（standard.md）：
 *       - 任务只在 App 层创建（STD-501）；BSP/Middleware 禁止 osThreadNew
 *       - 任务间通信只用 osMessageQueue/osSemaphore/osMutex/osEventFlags（STD-502）
 *       - 公共句柄用 g_ 前缀导出，其余任务实现细节 static 锁在 .c 内（STD-203）
 */
#ifndef __APP_TASK_H__
#define __APP_TASK_H__

/* ============================== includes ============================== */
#include <stdint.h>
#include "error_code.h"

/* ============================== exports =============================== */

/* 任务句柄（g_ 前缀，供诊断/监控使用；业务互传数据走队列，不走句柄） */
typedef struct {
    void *gphCtrlTask;      /* 控制环任务句柄   */
    void *gphCommTask;      /* 通信任务句柄     */
    void *gphMonitorTask;   /* 监控任务句柄     */
    void *gphCtrlQueue;     /* 控制指令队列     */
    void *gphCommQueue;     /* 通信上报队列     */
} AppTaskCtx_t;

extern AppTaskCtx_t g_stAppTaskCtx;

/* ============================ public API ============================= */

/**
 * @brief  创建全部任务与队列（一次性调用，建议在 main 初始化尾部调用）
 * @return ErrorCode_t
 */
ErrorCode_t App_Task_InitAll(void);

#endif /* __APP_TASK_H__ */
