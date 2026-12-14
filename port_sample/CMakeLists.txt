# 平台适配层示例：只做「头文件查找」和「可选编译」，默认不参与构建。
#
# 用法（外部仓）：
#   add_subdirectory(port)                      # 或自己 add_library
#   set(AIPI_OS_PORT_SAMPLE_BUILD ON CACHE BOOL "" FORCE)   # 想把它编成库时

cmake_minimum_required(VERSION 3.16)

# 制品头文件查找：先看制品仓布局（libs/axk/port_sample -> libs/axk/include），
# 再退回仓库根下的 libs/axk/include。外部仓自带的同名头文件不会顶替这里的结果。
find_path(AXK_INCLUDE_DIR
    NAMES axk/kernel/axk_osal.h axk/platform/axk_port.h
    HINTS
        ${CMAKE_CURRENT_LIST_DIR}/../include
        ${CMAKE_CURRENT_LIST_DIR}/../libs/axk/include
        ${CMAKE_SOURCE_DIR}/libs/axk/include
    DOC "AiPi-OS 公共头文件目录（制品提供）")

if(NOT AXK_INCLUDE_DIR)
    message(FATAL_ERROR
        "找不到 AiPi-OS 头文件。\n"
        "  1) git submodule update --init libs/axk\n"
        "  2) 或 -DAXK_INCLUDE_DIR=<制品>/include\n"
        "  要找的文件：axk/kernel/axk_osal.h、axk/platform/axk_port.h")
endif()
message(STATUS "[aipi_os_port_sample] AXK_INCLUDE_DIR = ${AXK_INCLUDE_DIR}")

option(AIPI_OS_PORT_SAMPLE_BUILD "把示例适配层编成静态库（会与真实 port 抢 g_axk_* 符号，慎开）" OFF)

if(AIPI_OS_PORT_SAMPLE_BUILD AND NOT TARGET aipi_os_port_sample)
    add_library(aipi_os_port_sample STATIC
        aipi_os_port_sample.c
        aipi_os_osal_sample.c
        aipi_os_link_sample.c)   # 上位机链路后端样例：把 g_axk_port.chan_* 适配成 axk_link_ops_t
    target_include_directories(aipi_os_port_sample PRIVATE ${AXK_INCLUDE_DIR})
endif()
