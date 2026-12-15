/**
 * @file    bsp_{{MODULE_LOWER}}.c
 * @brief   板级 {{MODULE_UPPER}} 驱动 —— [一句话说明本模块功能]
 * @author  {{AUTHOR}}
 * @date    {{DATE}}
 * @version v1.0  {{DATE}}  {{AUTHOR}}  初版
 *
 * @note 规范要点（standard.md）：
 *       - 内部变量/函数一律 static（STD-203）
 *       - 统一返回 ErrorCode_t（STD-401）；编程错误用 ASSERT，运行错误返回错误码（STD-403）
 *       - 本文件属于 BSP 层：禁止 osThreadNew、禁止 osDelay、禁止 HAL_Delay、禁止 printf（STD-501/1202/1301）
 */
#include "bsp_{{MODULE_LOWER}}.h"

/* ============================== includes ============================== */
/* 本文件对应的 .h 必须第一个 include（STD-1103） */

/* ============================== defines =============================== */
/* 宏全大写并注明单位（STD-305/307） */
#define BSP{{MODULE_UPPER}}_TIMEOUT_MS      100U

/* ============================= module vars ============================ */
/* 变量命名 = [作用域]_[类型][语义名]（STD-304）；文件内状态用 s_ 前缀 + static */
static bool s_bInitDone = false;

/* ============================ private API ============================= */
static ErrorCode_t Priv_{{MODULE_LOWER}}_CheckParam(BSP{{MODULE_UPPER}}State_t enState);

/**
 * @brief  参数合法性检查（编程错误走 ASSERT，运行错误返回错误码）
 */
static ErrorCode_t Priv_{{MODULE_LOWER}}_CheckParam(BSP{{MODULE_UPPER}}State_t enState)
{
    if ((enState != BSP_{{MODULE_UPPER}}_STATE_OFF) &&
        (enState != BSP_{{MODULE_UPPER}}_STATE_ON) &&
        (enState != BSP_{{MODULE_UPPER}}_STATE_TOGGLE)) {
        LOG_E("BSP{{MODULE_UPPER}}", "invalid state %d", (int)enState);
        return ERR_BSP{{MODULE_UPPER}}_PARAM;
    }
    return ERR_NONE;
}

/* ============================ public API ============================== */

ErrorCode_t BSP_{{MODULE_UPPER}}_Init(void)
{
    ErrorCode_t err = ERR_NONE;

    if (s_bInitDone) {
        LOG_W("BSP{{MODULE_UPPER}}", "already initialized");
        return ERR_NONE;                        /* 幂等：重复初始化直接成功 */
    }

    /* TODO: 在此填充 HAL/GPIO 初始化代码（不写业务逻辑，只做驱动封装） */
    /* 例：
       GPIO_InitTypeDef stGpio = {0};
       __HAL_RCC_GPIOx_CLK_ENABLE();
       stGpio.Pin   = BSP{{MODULE_UPPER}}_PIN;
       stGpio.Mode  = GPIO_MODE_OUTPUT_PP;
       stGpio.Speed = GPIO_SPEED_FREQ_LOW;
       HAL_GPIO_Init(BSP{{MODULE_UPPER}}_PORT, &stGpio);
     */

    if (err == ERR_NONE) {
        s_bInitDone = true;
        LOG_I("BSP{{MODULE_UPPER}}", "init ok");
    }
    return err;
}

ErrorCode_t BSP_{{MODULE_UPPER}}_DeInit(void)
{
    if (!s_bInitDone) {
        return ERR_BSP{{MODULE_UPPER}}_NOT_INIT;
    }
    /* TODO: HAL_{{MODULE_UPPER}}_DeInit(...) */
    s_bInitDone = false;
    return ERR_NONE;
}

ErrorCode_t BSP_{{MODULE_UPPER}}_SetState(BSP{{MODULE_UPPER}}State_t enState)
{
    ErrorCode_t err;

    ASSERT(enState >= BSP_{{MODULE_UPPER}}_STATE_OFF && enState <= BSP_{{MODULE_UPPER}}_STATE_TOGGLE); /* 编程错误 */

    if (!s_bInitDone) {
        LOG_E("BSP{{MODULE_UPPER}}", "not initialized");
        return ERR_BSP{{MODULE_UPPER}}_NOT_INIT;
    }

    err = Priv_{{MODULE_LOWER}}_CheckParam(enState);
    if (err != ERR_NONE) {
        return err;
    }

    /* TODO: 按 enState 操作外设；禁止在此 osDelay/HAL_Delay/printf */
    LOG_D("BSP{{MODULE_UPPER}}", "state=%d", (int)enState);
    return ERR_NONE;
}

/* ============================== end of file =========================== */
