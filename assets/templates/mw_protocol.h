/**
 * @file    mw_protocol.h
 * @brief   通用二进制帧协议 —— 帧头同步 + CRC16-CCITT 校验 + 逐字节状态机解析 + 组帧
 * @author  {{AUTHOR}}
 * @date    {{DATE}}
 * @version v1.0  {{DATE}}  {{AUTHOR}}  初版
 *
 * @note Middleware 层：纯算法，不碰硬件。字节流入口 MW_PROTO_Feed() 由 App 层喂数
 *       （来源可为 UART/RS485/CDC），发送出口 MW_PROTO_BuildFrame() 产出帧缓冲，
 *       由 App 层调用 BSP 下发 —— 分层约定见 standard.md STD-104。
 *
 * 帧结构（小端）：
 *   | 帧头 2B | 命令 1B | 长度 1B | 数据 NB | CRC16 2B |
 *   帧头固定；LEN 只计入 DATA；CRC16-CCITT-FALSE 覆盖 命令+长度+数据。
 *   应答帧：命令字最高位置 1（CMD | 0x80）。
 */
#ifndef __MW_PROTOCOL_H__
#define __MW_PROTOCOL_H__

/* ============================== includes ============================== */
#include <stdint.h>
#include "error_code.h"

/* ============================== exports =============================== */

#define MW_PROTO_HEAD0          0xA5U
#define MW_PROTO_HEAD1          0x5AU
#define MW_PROTO_MAX_DATA       60U     /* 单帧最大数据域（含 CRC 后总长 ≤ 66B） */
#define MW_PROTO_INVALID_CMD    0xFFU   /* NAK/错误应答命令字 */

/** 命令字（项目自定义段从 0x20 起） */
typedef enum {
    MW_PROTO_CMD_PING          = 0x55,
    MW_PROTO_CMD_ACK           = 0x80 | 0x55,
    MW_PROTO_CMD_NAK           = 0xFF,
} MW_ProtoCmd_t;

/** 解析回调：一帧通过 CRC 后回调，CMD/DATA/LEN 为净内容 */
typedef void (*MW_ProtoHandler_t)(uint8_t u8Cmd, const uint8_t *pu8Data, uint8_t u8Len);

/* ============================ public API ============================= */

/**
 * @brief  初始化解析状态机并注册帧回调
 */
ErrorCode_t MW_PROTO_Init(MW_ProtoHandler_t fnHandler);

/**
 * @brief  逐字节喂入接收流（状态机推进；任何时刻非阻塞）
 * @note   CRC 错帧：回调 CMD=NAK + DATA=CRC 错误码，由上位机重发；本函数始终返回
 *         下一字节继续等（状态机自动重新同步到帧头）。
 */
void MW_PROTO_Feed(uint8_t u8Byte);

/**
 * @brief  组帧发送：拼帧 + 计算 CRC，整帧回调到发送出口
 * @param  pu8Out     输出缓冲（容量 >= LEN + 6）
 * @return 帧总长（含帧头与 CRC）；-1 参数错
 */
int32_t MW_PROTO_BuildFrame(uint8_t u8Cmd, const uint8_t *pu8Data, uint8_t u8Len,
                            uint8_t *pu8Out);

/**
 * @brief  CRC16-CCITT-FALSE：初值 0xFFFF，多项式 0x1021，先发低字节
 */
uint16_t MW_PROTO_Crc16Ccitt(const uint8_t *pu8Data, uint16_t u16Len);

/**
 * @brief  增量 CRC：从上次余量继续算（接收侧分段校验 CMD/LEN → DATA 用）
 */
uint16_t MW_PROTO_Crc16CcittUpdate(uint16_t u16Crc, const uint8_t *pu8Data, uint16_t u16Len);

#endif /* __MW_PROTOCOL_H__ */
