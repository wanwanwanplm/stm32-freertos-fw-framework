/**
 * @file    error_code.h
 * @brief   全局错误码定义 —— 统一 ErrorCode_t 返回类型
 * @author  {{AUTHOR}}
 * @date    {{DATE}}
 * @version v1.0  {{DATE}}  {{AUTHOR}}  初版
 *
 * @note 规范要点（standard.md）：
 *       - 所有业务 API 统一返回 ErrorCode_t，禁止裸 0/-1（STD-401）
 *       - 编程错误用 ASSERT，运行错误返回错误码（STD-403）
 *       - ISR 内禁止 printf/LOG（STD-404/601），错误经队列转任务记录
 */
#ifndef __ERROR_CODE_H__
#define __ERROR_CODE_H__

/* ============================== includes ============================== */
#include <stdint.h>

/* ============================== exports =============================== */

/** 全局错误码：ERR_NONE=0 恒为成功；模块错误码带模块前缀（STD-402） */
typedef enum {
    ERR_NONE = 0,

    /* ---- 通用错误 ---- */
    ERR_PARAM       = 0x0100,   /* 参数非法         */
    ERR_TIMEOUT     = 0x0101,   /* 超时             */
    ERR_BUSY        = 0x0102,   /* 资源忙           */
    ERR_NO_MEM      = 0x0103,   /* 内存不足         */
    ERR_NOT_INIT    = 0x0104,   /* 模块未初始化     */
    ERR_FAIL        = 0x01FF,   /* 通用失败         */

    /* ---- BSP 层（按模块追加，前缀 ERR_BSP_<模块>_） ---- */
    ERR_BSPLED_PARAM     = 0x0201,
    ERR_BSPLED_NOT_INIT  = 0x0202,

    /* ---- Middleware 层 ---- */
    ERR_MW_PROTOCOL_FRAME = 0x0301,

    /* ---- App 层 ---- */
    ERR_APP_TASK_RES     = 0x0401,   /* 任务/队列资源创建失败 */
    ERR_APP_TASK_PARAM   = 0x0402
} ErrorCode_t;

/**
 * @brief  断言宏：编程错误（不该发生的条件）挂起并打印位置
 * @note   Release 版可通过 PROJECT_ASSERT_ENABLE 裁剪为空（STD-403）
 */
#if PROJECT_ASSERT_ENABLE
#include <stdio.h>
#define ASSERT(expr)                                                        \
    do {                                                                    \
        if (!(expr)) {                                                      \
            printf("[ASSERT] %s:%d  %s\r\n", __FILE__, __LINE__, #expr);    \
            __asm volatile ("bkpt 0");                                      \
            while (1) { }                                                   \
        }                                                                   \
    } while (0)
#else
#define ASSERT(expr)      ((void)0)
#endif

#endif /* __ERROR_CODE_H__ */
