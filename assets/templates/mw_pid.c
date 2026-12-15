/**
 * @file    mw_pid.c
 * @brief   通用位置式 PID 实现 —— 积分分离 + 抗饱和反算 + 斜坡限幅
 * @author  {{AUTHOR}}
 * @date    {{DATE}}
 * @version v1.0  {{DATE}}  {{AUTHOR}}  初版
 *
 * @note Middleware 层：纯计算，无 RTOS 调用、无阻塞（STD-501）。
 */
#include "mw_pid.h"

/* ============================ public API ============================== */

void MW_PID_Config(MW_PID_t *pstPid, float fKp, float fKi, float fKd,
                   float fOutMin, float fOutMax, float fIntegSepErr, bool bAntiWindup)
{
    pstPid->fKp          = fKp;
    pstPid->fKi          = fKi;
    pstPid->fKd          = fKd;
    pstPid->fOutMin      = fOutMin;
    pstPid->fOutMax      = fOutMax;
    pstPid->fIntegSepErr = fIntegSepErr;
    pstPid->bAntiWindupBack = bAntiWindup;
}

void MW_PID_Reset(MW_PID_t *pstPid)
{
    pstPid->fInteg   = 0.0f;
    pstPid->fPrevErr = 0.0f;
}

float MW_PID_Compute(MW_PID_t *pstPid, float fErr)
{
    float fP, fI, fD, fOut;
    float fAbsErr = (fErr < 0.0f) ? -fErr : fErr;

    /* ---------- P ---------- */
    fP = pstPid->fKp * fErr;

    /* ---------- I：积分分离（|err| >= 分离阈值时本拍不积分，加速大误差段收敛） ---------- */
    if (fAbsErr < pstPid->fIntegSepErr) {
        pstPid->fInteg += pstPid->fKi * fErr;
    }
    fI = pstPid->fInteg;

    /* ---------- D（对原始误差求差分，保持符号与量纲） ---------- */
    fD = pstPid->fKd * (fErr - pstPid->fPrevErr);
    pstPid->fPrevErr = fErr;

    /* ---------- 合成 + 输出限幅 + 抗饱和反算 ---------- */
    fOut = fP + fI + fD;
    if (fOut > pstPid->fOutMax) {
        if (pstPid->bAntiWindupBack) {
            pstPid->fInteg -= (fOut - pstPid->fOutMax);  /* 溢出量反算积分，防饱和 */
        }
        fOut = pstPid->fOutMax;
    } else if (fOut < pstPid->fOutMin) {
        if (pstPid->bAntiWindupBack) {
            pstPid->fInteg -= (fOut - pstPid->fOutMin);  /* fOutMin - fOut > 0，积分回退 */
        }
        fOut = pstPid->fOutMin;
    }

    return fOut;
}

float MW_PID_MinSelect(float fCvOut, float fCcOut, bool *pbCvActive)
{
    if (fCvOut <= fCcOut) {
        if (pbCvActive != (bool *)0) { *pbCvActive = true; }
        return fCvOut;
    }
    if (pbCvActive != (bool *)0) { *pbCvActive = false; }
    return fCcOut;
}

float MW_PID_RampLimit(float fTarget, float fCur, float fStep)
{
    float fDelta = fTarget - fCur;

    if (fDelta > fStep) { return fCur + fStep; }
    if (fDelta < -fStep) { return fCur - fStep; }
    return fTarget;
}

/* ============================== end of file =========================== */
