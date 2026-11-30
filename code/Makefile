# ============================================================================
#  《机器人下位机串口协议解析与遥测数据管理程序设计》构建脚本
#
#  目标：
#    make          编译全部模块，生成 build/telemetry
#    make test     编译并运行单元测试（退出码 0 当且仅当无 FAIL）
#    make demo     生成 data/replay.bin 并回放，打印统计
#    make clean    清理 build/ 与 data/ 运行产物
#
#  编译选项：-std=c11 -Wall -Wextra -O2（零警告是验收硬指标）
# ============================================================================

CC      ?= gcc
CFLAGS  ?= -std=c11 -Wall -Wextra -O2
CPPFLAGS += -Iinclude

BUILD_DIR := build
OBJ_DIR   := $(BUILD_DIR)/obj
BIN       := $(BUILD_DIR)/telemetry
TEST_BIN  := $(BUILD_DIR)/run_tests
DATA_DIR  := data
PYTHON    ?= python3

LIB_SRCS := $(filter-out src/main.c,$(wildcard src/*.c))
LIB_OBJS := $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(LIB_SRCS))
MAIN_OBJ := $(OBJ_DIR)/main.o
TEST_OBJ := $(OBJ_DIR)/test_main.o
DEPS     := $(LIB_OBJS:.o=.d) $(MAIN_OBJ:.o=.d) $(TEST_OBJ:.o=.d)

.PHONY: all test demo clean run gen

all: $(BIN)

# 目录按需创建（order-only prerequisite，避免每次重建）
$(OBJ_DIR) $(DATA_DIR) $(BUILD_DIR):
	mkdir -p $@

$(OBJ_DIR)/%.o: src/%.c | $(OBJ_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(TEST_OBJ): tests/test_main.c | $(OBJ_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BIN): $(LIB_OBJS) $(MAIN_OBJ)
	$(CC) $(CFLAGS) $^ -o $@

$(TEST_BIN): $(LIB_OBJS) $(TEST_OBJ)
	$(CC) $(CFLAGS) $^ -o $@

# 单元测试：已实现用例 PASS、TODO 用例 SKIP、无 FAIL，退出码 0 当且仅当无 FAIL
test: $(TEST_BIN)
	@echo "=== make test: 运行单元测试 ==="
	./$(TEST_BIN)

# 演示数据：固定随机种子生成 1000 正常帧 + 坏帧 + 粘包 + 半包 + 噪声
$(DATA_DIR)/replay.bin: tools/gen_replay.py | $(DATA_DIR)
	$(PYTHON) tools/gen_replay.py

# 演示：解析回放数据并打印统计（帧/错误/历史/日志大小）
demo: $(BIN) $(DATA_DIR)/replay.bin
	@echo "=== make demo: 回放 data/replay.bin ==="
	./$(BIN) replay
	@echo "--- 运行产物 ---"
	@ls -l $(DATA_DIR)/replay.bin $(DATA_DIR)/telemetry.log

# 手动运行：make run 可额外传参，如 make run ARGS="generate 2000 7"
run: $(BIN)
	./$(BIN) $(ARGS)

clean:
	rm -rf $(BUILD_DIR) $(DATA_DIR)

-include $(DEPS)
