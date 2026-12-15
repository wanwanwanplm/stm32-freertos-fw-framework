/**
 * @file    project_config.h
 * @brief   项目级配置 —— 日志级别、断言开关等全局裁剪项
 * @author  {{AUTHOR}}
 * @date    {{DATE}}
 * @version v1.0  {{DATE}}  {{AUTHOR}}  初版
 *
 * @note 规范要点（standard.md）：
 *       - 日志统一走 LOG_E/W/I/D 宏，编译期按 PROJECT_LOG_LEVEL 裁剪（STD-405/1303）
 *       - 业务代码禁止直接 printf（STD-1301），本文件是日志宏唯一定义点
 *       - Release 固件建议 PROJECT_LOG_LEVEL = PROJECT_LOG_LEVEL_ERROR
 */
#ifndef __PROJECT_CONFIG_H__
#define __PROJECT_CONFIG_H__

/* ============================ 项目信息 ================================ */
#define PROJECT_NAME            "{{PROJECT_NAME}}"
#define PROJECT_VERSION_MAJOR   1U
#define PROJECT_VERSION_MINOR   0U

/* ============================ 日志配置 ================================ */
/* 日志级别：数值越低越严格，低于设定级别的编译期删除 */
typedef enum {
    PROJECT_LOG_LEVEL_NONE  = 0,    /* 全部关闭（Release 推荐） */
    PROJECT_LOG_LEVEL_ERROR = 1,    /* 仅 LOG_E */
    PROJECT_LOG_LEVEL_WARN  = 2,    /* LOG_E / LOG_W */
    PROJECT_LOG_LEVEL_INFO  = 3,    /* + LOG_I */
    PROJECT_LOG_LEVEL_DEBUG = 4     /* 全开（Debug 用） */
} ProjectLogLevel_t;

#ifndef PROJECT_LOG_LEVEL
#define PROJECT_LOG_LEVEL       PROJECT_LOG_LEVEL_DEBUG
#endif

/* 日志输出函数：重定向到调试串口（业务代码禁止直接调用 printf，STD-1301） */
#include <stdio.h>

#if (PROJECT_LOG_LEVEL >= PROJECT_LOG_LEVEL_ERROR)
#define LOG_E(tag, fmt, ...)    (void)printf("[E][%s] " fmt "\r\n", tag, ##__VA_ARGS__)
#else
#define LOG_E(tag, fmt, ...)    ((void)0)
#endif

#if (PROJECT_LOG_LEVEL >= PROJECT_LOG_LEVEL_WARN)
#define LOG_W(tag, fmt, ...)    (void)printf("[W][%s] " fmt "\r\n", tag, ##__VA_ARGS__)
#else
#define LOG_W(tag, fmt, ...)    ((void)0)
#endif

#if (PROJECT_LOG_LEVEL >= PROJECT_LOG_LEVEL_INFO)
#define LOG_I(tag, fmt, ...)    (void)printf("[I][%s] " fmt "\r\n", tag, ##__VA_ARGS__)
#else
#define LOG_I(tag, fmt, ...)    ((void)0)
#endif

#if (PROJECT_LOG_LEVEL >= PROJECT_LOG_LEVEL_DEBUG)
#define LOG_D(tag, fmt, ...)    (void)printf("[D][%s] " fmt "\r\n", tag, ##__VA_ARGS__)
#else
#define LOG_D(tag, fmt, ...)    ((void)0)
#endif

/* ============================ 断言配置 ================================ */
/* 编程错误断言开关：Debug 开、Release 可关（STD-403） */
#ifndef PROJECT_ASSERT_ENABLE
#define PROJECT_ASSERT_ENABLE   1
#endif

/* ============================ 通用定义 ================================ */
#define ARRAY_SIZE(a)           (sizeof(a) / sizeof((a)[0]))
#define UNUSED(x)               ((void)(x))

#endif /* __PROJECT_CONFIG_H__ */
