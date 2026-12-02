# === Сборка этапов 1–8 (максимум 5 папок: src, common, tools, scripts, tests) ===
# Все скомпилированные файлы (.o, .bin, загрузчики) складываются в build/
CLANG   ?= clang
CC      ?= gcc
ARCH_INC := /usr/include/$(shell $(CC) -print-multiarch)
BPF_CFLAGS := -target bpf -O2 -Wall -I$(ARCH_INC) -Icommon
CFLAGS  ?= -O2 -Wall -Wextra

SRC := src
COMMON := common
TOOLS_DIR := tools
BUILD := build

# BPF-объекты и байткод (в build/)
BPF_OBJS := $(BUILD)/pass.bpf.o $(BUILD)/ip_block.bpf.o $(BUILD)/rps.bpf.o $(BUILD)/xml.bpf.o $(BUILD)/rps_libbpf.bpf.o
BPF_BINS := $(BUILD)/pass.bpf.bin $(BUILD)/ip_block.bpf.bin

# Userspace-загрузчики (в build/)
TOOLS := $(BUILD)/load_xdp $(BUILD)/rps_loader $(BUILD)/bpfinfo $(BUILD)/xml_loader $(BUILD)/rps_libbpf

all: $(BPF_BINS) $(TOOLS) $(BPF_OBJS)

$(BUILD):
	mkdir -p $@

# --- BPF объектные файлы ---
$(BUILD)/pass.bpf.o: $(SRC)/pass.bpf.c | $(BUILD)
	$(CLANG) $(BPF_CFLAGS) -c $< -o $@

$(BUILD)/ip_block.bpf.o: $(SRC)/ip_block.bpf.c | $(BUILD)
	$(CLANG) $(BPF_CFLAGS) -c $< -o $@

$(BUILD)/rps.bpf.o: $(SRC)/rps.bpf.c | $(BUILD)
	$(CLANG) $(BPF_CFLAGS) -mcpu=v3 -c $< -o $@

$(BUILD)/xml.bpf.o: $(SRC)/xml.bpf.c | $(BUILD)
	$(CLANG) $(BPF_CFLAGS) -mcpu=v3 -c $< -o $@

$(BUILD)/rps_libbpf.bpf.o: $(SRC)/rps_libbpf.bpf.c $(SRC)/rps_libbpf.h | $(BUILD)
	$(CLANG) -target bpf -mcpu=v3 -g -O2 -Wall -I$(ARCH_INC) -I$(COMMON) -c $< -o $@

# --- BPF .bin файлы (извлечение секции xdp) ---
$(BUILD)/pass.bpf.bin: $(BUILD)/pass.bpf.o | $(BUILD)
	llvm-objcopy --dump-section xdp=$@ $< /dev/null

$(BUILD)/ip_block.bpf.bin: $(BUILD)/ip_block.bpf.o | $(BUILD)
	llvm-objcopy --dump-section xdp=$@ $< /dev/null

# --- Userspace загрузчики ---
$(BUILD)/load_xdp: $(SRC)/load_xdp.c $(wildcard $(COMMON)/*.h) | $(BUILD)
	$(CC) $(CFLAGS) -I$(COMMON) $< common/lab_common.c -o $@

$(BUILD)/rps_loader: $(SRC)/rps_loader.c $(COMMON)/elf_loader.c $(wildcard $(COMMON)/*.h) | $(BUILD)
	$(CC) $(CFLAGS) -I$(COMMON) $(SRC)/rps_loader.c $(COMMON)/elf_loader.c common/lab_common.c -o $@

$(BUILD)/xml_loader: $(SRC)/xml_loader.c $(COMMON)/elf_loader.c $(wildcard $(COMMON)/*.h) $(SRC)/xml.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(COMMON) -I$(SRC) $(SRC)/xml_loader.c $(COMMON)/elf_loader.c common/lab_common.c -o $@

$(BUILD)/bpfinfo: $(TOOLS_DIR)/bpfinfo.c $(wildcard $(COMMON)/*.h) | $(BUILD)
	$(CC) $(CFLAGS) -I$(COMMON) $(TOOLS_DIR)/bpfinfo.c -o $@

$(BUILD)/rps_libbpf: $(SRC)/rps_libbpf.c $(SRC)/rps_libbpf.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(SRC) $(SRC)/rps_libbpf.c -o $@ -lbpf -lelf -lz

clean:
	rm -rf $(BUILD) bpfinfo ip_block.bpf.bin ip_block.bpf.o load_xdp pass.bpf.bin pass.bpf.o rps.bpf.o rps_libbpf.bpf.o rps_libbpf rps_loader xml.bpf.o xml_loader

.PHONY: all clean
