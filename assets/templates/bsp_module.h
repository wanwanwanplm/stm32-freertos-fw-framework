/**
 * @file    bsp_{{MODULE_LOWER}}.h
 * @brief   板级 {{MODULE_UPPER}} 驱动 —— [一句话说明本模块功能]
 * @author  {{AUTHOR}}
 * @date    {{DATE}}
 * @version v1.0  {{DATE}}  {{AUTHOR}}  初版
 *
 * @note 本模块为 BSP 层：封装 HAL 外设操作，供 App/Middleware 调用。
 *       不允许创建任务、不允许阻塞等待、不允许 include App 层头文件。
 */
#ifndef __BSP_{{MODULE_UPPER}}_H__
#define __BSP_{{MODULE_UPPER}}_H__

/* ============================== includes ============================== */
#include <stdint.h>
#include <stdbool.h>
#include "error_code.h"

/* ============================== exports ============================== */

/* 公共类型定义（_t 后缀，见 standard.md STD-306） */
typedef enum {
    BSP_{{MODULE_UPPER}}_STATE_OFF = 0,
    BSP_{{MODULE_UPPER}}_STATE_ON,
    BSP_{{MODULE_UPPER}}_STATE_TOGGLE
} BSP{{MODULE_UPPER}}State_t;

/* ============================ public API ============================= */
/* 非 static 函数命名 = 层_模块_动作（STD-301），统一返回 ErrorCode_t（STD-401） */

/**
 * @brief  初始化 {{MODULE_UPPER}} 模块
 * @note   重复调用安全（幂等，s_bInitDone 保护）
 * @return ErrorCode_t
 */
ErrorCode_t BSP_{{MODULE_UPPER}}_Init(void);

/**
 * @brief  反初始化 {{MODULE_UPPER}} 模块
 * @return ErrorCode_t
 */
ErrorCode_t BSP_{{MODULE_UPPER}}_DeInit(void);

/**
 * @brief  设置 {{MODULE_UPPER}} 状态
 * @param  enState  目标状态（见 BSP{{MODULE_UPPER}}State_t）
 * @return ErrorCode_t
 */
ErrorCode_t BSP_{{MODULE_UPPER}}_SetState(BSP{{MODULE_UPPER}}State_t enState);

#endif /* __BSP_{{MODULE_UPPER}}_H__ */
