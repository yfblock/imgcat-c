# imgcat

在终端中显示图片的 C 程序，支持静态编译，适用于嵌入式 Linux 环境。

## 特性

- 支持多种图片格式：JPEG, PNG, BMP, GIF, TGA, PSD, HDR, PIC, PNM
- 多种显示模式：
  - **blocks** - Unicode 方块字符 + 真彩色（默认，效果好）
  - **ascii** - 彩色 ASCII 艺术（兼容性最好）
  - **iterm2** - iTerm2/Konsole 内联图片协议（最佳质量）
  - **sixel** - Sixel 图形（需要终端支持）
- 无外部依赖，使用 stb_image 单头文件库
- 支持静态编译，适合嵌入式环境

## 编译

### 动态编译（用于测试）

```bash
make
```

### 静态编译（用于嵌入式系统）

```bash
make static
```

### 交叉编译

```bash
# ARM
make arm

# RISC-V
make riscv

# MIPS
make mips

# 或者手动指定编译器
CC=your-cross-compiler make static
```

### 优化大小

```bash
make release  # 优化大小并 strip 符号
```

## 使用方法

```bash
# 显示图片（默认使用 blocks 模式）
./imgcat image.png

# 指定显示模式
./imgcat -m ascii image.jpg
./imgcat -m blocks image.png
./imgcat -m iterm2 image.png
./imgcat -m sixel image.png

# 指定最大宽度和高度
./imgcat -w 80 -h 24 image.png

# 只显示图片信息
./imgcat -i image.png
```

## 显示模式说明

| 模式 | 说明 | 兼容性 |
|------|------|--------|
| blocks | 使用 Unicode 方块字符 ▀ 和真彩色 | 需要支持 Unicode 和真彩色的终端 |
| ascii | 使用 ASCII 字符和 256 色 | 几乎所有终端都支持 |
| iterm2 | 使用 iTerm2 内联图片协议 | iTerm2, Konsole, WezTerm 等 |
| sixel | 使用 Sixel 图形协议 | xterm, mlterm, foot 等 |

## 通过串口使用

如果你使用 picocom 通过串口连接嵌入式 Linux 开发板：

1. 将编译好的静态二进制文件传输到开发板
2. 确保终端模拟器支持所选的显示模式
3. 对于串口连接，推荐使用 `ascii` 模式以获得最佳兼容性

```bash
# 在开发板上
./imgcat -m ascii /path/to/image.png
```

## 许可证

- imgcat.c: MIT License
- stb_image.h: Public Domain (by Sean Barrett)
