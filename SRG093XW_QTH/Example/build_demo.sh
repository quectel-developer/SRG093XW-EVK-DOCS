#!/bin/sh
# DEMO 模式独立编译脚本
# 用途：编译 main_demo.c 生成 .output/qth_linux.bin
# 特点：不修改包内 makefile，复用 makefile.mk 中的源文件列表、头文件目录与编译参数
# 用法：sh build_demo.sh
# 要求：GNU make >= 4.0（.RECIPEPREFIX），板端 /opt/gcc 工具链已安装
set -e

cd "$(dirname "$0")"

if [ "$(uname -m)" = "aarch64" ]; then
    export PATH=/opt/gcc/usr/local/bin:/opt/gcc/usr/bin:$PATH
    export LD_LIBRARY_PATH=/opt/gcc/usr/lib/aarch64-linux-gnu:/opt/gcc/usr/lib:$LD_LIBRARY_PATH
fi

make -f - DEMO <<'MK'
.RECIPEPREFIX = >
include makefile.mk

TARGET_NAME := $(OBJS_DIR)/qth_linux
SOURCE_FILES_DEMO += $(SOURCE_FILES) main_demo.c $(wildcard mbedtls/mbedtls/*.c)
O_FILES_DEMO = ${addprefix $(OBJS_DIR)/,$(SOURCE_FILES_DEMO:.c=.o)}
INC_DIR = ${addprefix -I ,$(HEADER_DIRS)}

DEMO: $(O_FILES_DEMO)
> $(CC) $^ -o $(TARGET_NAME).bin  $(LDFLAGS)

$(OBJS_DIR)/%.o : %.c
> @mkdir -p $(dir $@)
> $(CC) $(CFLAGS) $(INC_DIR) -c $< -o $@
MK

echo "[build_demo] done: .output/qth_linux.bin"
