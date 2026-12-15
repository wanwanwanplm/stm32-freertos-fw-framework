/**
 * @file    mw_pid.h
 * @brief   通用位置式 PID —— 积分分离 + 输出限幅反算抗饱和 + 斜坡软启动限幅器
 * @author  {{AUTHOR}}
 * @date    {{DATE}}
 * @version v1.0  {{DATE}}  {{AUTHOR}}  初版
 *
 * @note Middleware 层：无硬件依赖、不建任务、不阻塞（STD-501）。
 *       所有参数为 float，量纲由调用方定义（mV/mA/‰ 等），换算在 App 层完成。
 */
#ifndef __MW_PID_H__
#define __MW_PID_H__

/* ============================== includes ============================== */
#include <stdint.h>
#include <stdbool.h>

/* ============================== exports =============================== */

/** 单环 PID 上下文 */
typedef struct {
    /* 参数（调参热区：上位机在线修改的就是这三行） */
    float fKp;
    float fKi;
    float fKd;
    /* 内部状态（MW_PID_Reset 清零） */
    float fInteg;              /* 积分累加     */
    float fPrevErr;            /* 上拍误差     */
    /* 限幅配置 */
    float fOutMin;             /* 输出下限     */
    float fOutMax;             /* 输出上限     */
    float fIntegSepErr;        /* 积分分离阈值：|err| > 此值时本拍不积分（大误差去积分） */
    bool  bAntiWindupBack;     /* true=输出触限时按溢出量反算积分（抗饱和） */
} MW_PID_t;

/**
 * @brief  配置 PID 参数与限幅（不重置积分状态，改参不扰运行）
 */
void MW_PID_Config(MW_PID_t *pstPid, float fKp, float fKi, float fKd,
                   float fOutMin, float fOutMax, float fIntegSepErr, bool bAntiWindup);

/**
 * @brief  重置内部状态（模式切换/输出重新使能时调用，防旧积分冲击）
 */
void MW_PID_Reset(MW_PID_t *pstPid);

/**
 * @brief  位置式 PID 单步计算
 * @param  pstPid  PID 上下文
 * @param  fErr    误差 = 设定 - 反馈（调用方算好符号）
 * @return 输出（已限幅到 [fOutMin, fOutMax]）
 * @note   积分分离：|fErr| > fIntegSepErr 时积分项不累加（加速大误差段收敛）；
 *         抗饱和：输出触限且误差与限幅同向时按溢出量反减积分。
 */
float MW_PID_Compute(MW_PID_t *pstPid, float fErr);

/**
 * @brief  CV/CC 最小值选择器（双环自动切换恒压/恒流）
 * @return 两环输出中较小者（取 min 的环路即当前起控环路）
 * @note   调用方可用返回值比较知道当前工作在 CV 还是 CC；单执行器拓扑直接用返回值，
 *         双执行器拓扑分别下发（见调用方架构设计）。
 */
float MW_PID_MinSelect(float fCvOut, float fCcOut, bool *pbCvActive);

/**
 * @brief  斜坡软启动限幅器：限制输出每拍最大变化量
 * @param  fTarget  目标值
 * @param  fCur     当前值（函数返回新值，调用方自持状态）
 * @param  fStep    每拍最大步进（= 速率/控制频率，注释注明单位）
 * @return fCur 向 fTarget 前进 fStep 后的值（防过冲软启动/软关断通用）
 */
float MW_PID_RampLimit(float fTarget, float fCur, float fStep);

#endif /* __MW_PID_H__ */
