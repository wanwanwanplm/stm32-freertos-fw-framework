/**
 * @file    mw_protocol.c
 * @brief   通用二进制帧协议实现 —— 逐字节状态机 + CRC16-CCITT + 组帧
 * @author  {{AUTHOR}}
 * @date    {{DATE}}
 * @version v1.0  {{DATE}}  {{AUTHOR}}  初版
 *
 * @note Middleware 层：无硬件、无阻塞；ISR 安全（状态机仅纯内存操作）。
 */
#include "mw_protocol.h"

/* ============================= module vars ============================ */

static MW_ProtoHandler_t s_fnHandler = (MW_ProtoHandler_t)0;
static uint8_t  s_u8State = 0;                          /* 状态机当前状态 */
static uint8_t  s_u8Cmd   = 0;
static uint8_t  s_u8Len   = 0;
static uint8_t  s_u8Idx   = 0;
static uint8_t  s_au8Data[MW_PROTO_MAX_DATA];
static uint8_t  s_u8CrcLo = 0, s_u8CrcHi = 0;

/* 解析状态 */
#define MW_ST_HEAD0     0U
#define MW_ST_HEAD1     1U
#define MW_ST_CMD       2U
#define MW_ST_LEN       3U
#define MW_ST_DATA      4U
#define MW_ST_CRC_LO    5U
#define MW_ST_CRC_HI    6U

/* ============================ private API ============================= */

/**
 * @brief  帧完整后校验 CRC；通过则上抛回调，错则回 NAK（触发上位机重发）
 * @note   CRC 覆盖 CMD + LEN + DATA，分段增量计算（CMD/LEN 单独、DATA 续算）
 */
static void Priv_Proto_Dispatch(void)
{
    uint16_t u16CrcCalc;
    uint8_t  u8Hdr[2];

    u8Hdr[0] = s_u8Cmd;
    u8Hdr[1] = s_u8Len;
    u16CrcCalc = MW_PROTO_Crc16Ccitt(u8Hdr, 2U);              /* CMD + LEN */
    u16CrcCalc = MW_PROTO_Crc16CcittUpdate(u16CrcCalc, s_au8Data, (uint16_t)s_u8Idx); /* + DATA */

    if ((uint8_t)(u16CrcCalc & 0xFFU) != s_u8CrcLo ||
        (uint8_t)(u16CrcCalc >> 8) != s_u8CrcHi) {
        if (s_fnHandler != (MW_ProtoHandler_t)0) {
            uint8_t u8Err = (uint8_t)ERR_PROTO_CRC;
            s_fnHandler(MW_PROTO_CMD_NAK, &u8Err, 1U);
        }
        return;                                 /* 状态机由 Feed 复位后重新同步 */
    }
    if ((s_u8Cmd & 0x80U) != 0U) { return; }    /* 收到的是应答帧：本实现忽略 */
    if (s_fnHandler != (MW_ProtoHandler_t)0) {
        s_fnHandler(s_u8Cmd, s_au8Data, s_u8Idx);
    }
}

/* ============================ public API ============================== */

ErrorCode_t MW_PROTO_Init(MW_ProtoHandler_t fnHandler)
{
    s_fnHandler = fnHandler;
    s_u8State = MW_ST_HEAD0;
    s_u8Idx   = 0U;
    return ERR_NONE;
}

void MW_PROTO_Feed(uint8_t u8Byte)
{
    switch (s_u8State) {
    case MW_ST_HEAD0:
        if (u8Byte == MW_PROTO_HEAD0) { s_u8State = MW_ST_HEAD1; }
        break;
    case MW_ST_HEAD1:
        if (u8Byte == MW_PROTO_HEAD1) { s_u8State = MW_ST_CMD; }
        else { s_u8State = MW_ST_HEAD0; }
        break;
    case MW_ST_CMD:
        s_u8Cmd = u8Byte;
        s_u8State = MW_ST_LEN;
        break;
    case MW_ST_LEN:
        s_u8Len = u8Byte;
        if (s_u8Len > MW_PROTO_MAX_DATA) { s_u8State = MW_ST_HEAD0; break; } /* 超长不收 */
        s_u8Idx = 0U;
        s_u8State = (s_u8Len == 0U) ? MW_ST_CRC_LO : MW_ST_DATA;
        break;
    case MW_ST_DATA:
        s_au8Data[s_u8Idx++] = u8Byte;
        if (s_u8Idx >= s_u8Len) { s_u8State = MW_ST_CRC_LO; }
        break;
    case MW_ST_CRC_LO:
        s_u8CrcLo = u8Byte;
        s_u8State = MW_ST_CRC_HI;
        break;
    case MW_ST_CRC_HI:
        s_u8CrcHi = u8Byte;
        Priv_Proto_Dispatch();
        s_u8State = MW_ST_HEAD0;                 /* 无论成败回空闲重新同步 */
        s_u8Idx   = 0U;
        break;
    default:
        s_u8State = MW_ST_HEAD0;
        break;
    }
}

int32_t MW_PROTO_BuildFrame(uint8_t u8Cmd, const uint8_t *pu8Data, uint8_t u8Len,
                            uint8_t *pu8Out)
{
    uint16_t u16Crc;
    uint16_t i;

    if ((u8Len > MW_PROTO_MAX_DATA) ||
        ((u8Len > 0U) && (pu8Data == (const uint8_t *)0)) ||
        (pu8Out == (uint8_t *)0)) {
        return -1;
    }

    pu8Out[0] = MW_PROTO_HEAD0;
    pu8Out[1] = MW_PROTO_HEAD1;
    pu8Out[2] = u8Cmd;
    pu8Out[3] = u8Len;
    for (i = 0U; i < u8Len; i++) { pu8Out[4U + i] = pu8Data[i]; }

    u16Crc = MW_PROTO_Crc16Ccitt(&pu8Out[2], (uint16_t)(2U + u8Len)); /* CMD+LEN+DATA */
    pu8Out[4U + u8Len]      = (uint8_t)(u16Crc & 0xFFU);   /* 低字节在前 */
    pu8Out[4U + u8Len + 1U] = (uint8_t)(u16Crc >> 8);

    return (int32_t)(6U + u8Len);
}

uint16_t MW_PROTO_Crc16Ccitt(const uint8_t *pu8Data, uint16_t u16Len)
{
    return MW_PROTO_Crc16CcittUpdate(0xFFFFU, pu8Data, u16Len);
}

uint16_t MW_PROTO_Crc16CcittUpdate(uint16_t u16Crc, const uint8_t *pu8Data, uint16_t u16Len)
{
    uint16_t i;
    uint8_t  u8Bit;

    for (i = 0U; i < u16Len; i++) {
        u16Crc ^= (uint16_t)((uint16_t)pu8Data[i] << 8);
        for (u8Bit = 0U; u8Bit < 8U; u8Bit++) {
            if ((u16Crc & 0x8000U) != 0U) { u16Crc = (uint16_t)((u16Crc << 1) ^ 0x1021U); }
            else { u16Crc = (uint16_t)(u16Crc << 1); }
        }
    }
    return u16Crc;
}

/* ============================== end of file =========================== */
