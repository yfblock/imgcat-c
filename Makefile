# Makefile for imgcat - static compilation

# Compiler settings
CC ?= gcc
CFLAGS = -O2 -Wall -Wextra -Wno-unused-parameter
LDFLAGS = -lm

# For cross-compilation (e.g., ARM embedded Linux)
# CROSS_COMPILE ?= arm-linux-gnueabihf-
# CC = $(CROSS_COMPILE)gcc

# Target
TARGET = imgcat
SRCS = imgcat.c
OBJS = $(SRCS:.c=.o)

# Default target (dynamic linking for testing)
all: $(TARGET)

# Dynamic build (for testing on host)
$(TARGET): $(SRCS) stb_image.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LDFLAGS)

# Static build (for embedded systems with glibc)
static: LDFLAGS = -static -lm
static: $(TARGET)

# Static build for musl (no PIE, needed for musl toolchains)
static-musl: CFLAGS += -no-pie -fno-pie
static-musl: LDFLAGS = -static -no-pie -lm
static-musl: $(TARGET)

# Debug build
debug: CFLAGS += -g -DDEBUG
debug: $(TARGET)

# Size-optimized build (for embedded systems)
small: CFLAGS = -Os -Wall -ffunction-sections -fdata-sections
small: LDFLAGS += -Wl,--gc-sections
small: $(TARGET)

# Strip symbols for smaller binary
strip: $(TARGET)
	strip --strip-all $(TARGET)

# Build and strip
release: small strip

# Cross-compile for ARM (adjust as needed)
arm: CC = arm-linux-gnueabihf-gcc
arm: $(TARGET)

# Cross-compile for RISC-V (adjust as needed)
riscv: CC = riscv64-linux-gnu-gcc
riscv: $(TARGET)

# Cross-compile for MIPS (adjust as needed)
mips: CC = mips-linux-gnu-gcc
mips: $(TARGET)

# Clean
clean:
	rm -f $(TARGET) $(OBJS)

# Install (optional)
PREFIX ?= /usr/local
install: $(TARGET)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/

.PHONY: all debug small strip release arm riscv mips clean install
