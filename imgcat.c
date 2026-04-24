/*
 * imgcat - Display images in terminal using various protocols
 * Supports: iTerm2 inline images, Sixel graphics, ASCII art fallback
 * 
 * Static compilation friendly - uses stb_image for decoding
 */

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#include "stb_image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>

/* Base64 encoding table */
static const char base64_table[] = 
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/* Base64 encode data */
static char *base64_encode(const unsigned char *data, size_t input_length, size_t *output_length) {
    *output_length = 4 * ((input_length + 2) / 3);
    
    char *encoded_data = (char *)malloc(*output_length + 1);
    if (encoded_data == NULL) return NULL;
    
    size_t i, j;
    for (i = 0, j = 0; i < input_length;) {
        uint32_t octet_a = i < input_length ? data[i++] : 0;
        uint32_t octet_b = i < input_length ? data[i++] : 0;
        uint32_t octet_c = i < input_length ? data[i++] : 0;
        
        uint32_t triple = (octet_a << 16) + (octet_b << 8) + octet_c;
        
        encoded_data[j++] = base64_table[(triple >> 18) & 0x3F];
        encoded_data[j++] = base64_table[(triple >> 12) & 0x3F];
        encoded_data[j++] = base64_table[(triple >> 6) & 0x3F];
        encoded_data[j++] = base64_table[triple & 0x3F];
    }
    
    /* Add padding */
    int mod = input_length % 3;
    if (mod > 0) {
        encoded_data[*output_length - 1] = '=';
        if (mod == 1) {
            encoded_data[*output_length - 2] = '=';
        }
    }
    
    encoded_data[*output_length] = '\0';
    return encoded_data;
}

/* Read entire file into memory */
static unsigned char *read_file(const char *filename, size_t *size) {
    FILE *f = fopen(filename, "rb");
    if (!f) {
        fprintf(stderr, "Error: Cannot open file '%s'\n", filename);
        return NULL;
    }
    
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    unsigned char *data = (unsigned char *)malloc(*size);
    if (!data) {
        fclose(f);
        fprintf(stderr, "Error: Memory allocation failed\n");
        return NULL;
    }
    
    if (fread(data, 1, *size, f) != *size) {
        free(data);
        fclose(f);
        fprintf(stderr, "Error: Failed to read file\n");
        return NULL;
    }
    
    fclose(f);
    return data;
}

/* Get terminal size in characters */
static void get_terminal_size(int *cols, int *rows) {
    /* First check environment variables */
    char *env_cols = getenv("IMGCAT_COLS");
    char *env_rows = getenv("IMGCAT_ROWS");
    
    if (env_cols && env_rows) {
        *cols = atoi(env_cols);
        *rows = atoi(env_rows);
        if (*cols > 0 && *rows > 0) return;
    }
    
    /* Fallback to COLUMNS and LINES (standard shell variables) */
    env_cols = getenv("COLUMNS");
    env_rows = getenv("LINES");
    
    if (env_cols && env_rows) {
        *cols = atoi(env_cols);
        *rows = atoi(env_rows);
        if (*cols > 0 && *rows > 0) return;
    }
    
    /* Try ioctl */
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        *cols = ws.ws_col;
        *rows = ws.ws_row;
        return;
    }
    
    /* Default for serial console */
    *cols = 120;
    *rows = 40;
}

/* Bilinear interpolation for smoother scaling */
static void get_pixel_bilinear(const unsigned char *pixels, int img_w, int img_h,
                                int channels, float fx, float fy,
                                int *r, int *g, int *b) {
    int x0 = (int)fx;
    int y0 = (int)fy;
    int x1 = x0 + 1;
    int y1 = y0 + 1;
    
    if (x1 >= img_w) x1 = img_w - 1;
    if (y1 >= img_h) y1 = img_h - 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    
    float dx = fx - x0;
    float dy = fy - y0;
    
    int idx00 = (y0 * img_w + x0) * channels;
    int idx01 = (y0 * img_w + x1) * channels;
    int idx10 = (y1 * img_w + x0) * channels;
    int idx11 = (y1 * img_w + x1) * channels;
    
    float r00 = pixels[idx00];
    float r01 = pixels[idx01];
    float r10 = pixels[idx10];
    float r11 = pixels[idx11];
    
    float g00 = channels > 1 ? pixels[idx00 + 1] : r00;
    float g01 = channels > 1 ? pixels[idx01 + 1] : r01;
    float g10 = channels > 1 ? pixels[idx10 + 1] : r10;
    float g11 = channels > 1 ? pixels[idx11 + 1] : r11;
    
    float b00 = channels > 2 ? pixels[idx00 + 2] : r00;
    float b01 = channels > 2 ? pixels[idx01 + 2] : r01;
    float b10 = channels > 2 ? pixels[idx10 + 2] : r10;
    float b11 = channels > 2 ? pixels[idx11 + 2] : r11;
    
    *r = (int)((r00 * (1-dx) + r01 * dx) * (1-dy) + (r10 * (1-dx) + r11 * dx) * dy);
    *g = (int)((g00 * (1-dx) + g01 * dx) * (1-dy) + (g10 * (1-dx) + g11 * dx) * dy);
    *b = (int)((b00 * (1-dx) + b01 * dx) * (1-dy) + (b10 * (1-dx) + b11 * dx) * dy);
}

/* Display image using iTerm2 inline image protocol */
static int display_iterm2(const char *filename, const unsigned char *file_data, 
                          size_t file_size, int width, int height) {
    size_t b64_len;
    char *b64_data = base64_encode(file_data, file_size, &b64_len);
    if (!b64_data) {
        fprintf(stderr, "Error: Base64 encoding failed\n");
        return -1;
    }
    
    /* iTerm2 inline image protocol:
     * ESC ] 1337 ; File = [arguments] : base64_data BEL
     */
    printf("\033]1337;File=inline=1");
    if (width > 0) printf(";width=%d", width);
    if (height > 0) printf(";height=%d", height);
    printf(":%s\007\n", b64_data);
    
    free(b64_data);
    return 0;
}

/* Convert RGB to ANSI 256 color */
static int rgb_to_ansi256(int r, int g, int b) {
    if (r == g && g == b) {
        if (r < 8) return 16;
        if (r > 248) return 231;
        return (int)((r - 8) / 247.0 * 24) + 232;
    }
    return 16 + (36 * (r / 51)) + (6 * (g / 51)) + (b / 51);
}

/* Display image as colored ASCII art */
static int display_ascii(const unsigned char *pixels, int img_w, int img_h, 
                         int channels, int max_width, int max_height) {
    /* Calculate display size maintaining aspect ratio */
    /* Each character is roughly 2:1 (height:width), so we compensate */
    float aspect = (float)img_w / (float)img_h;
    int disp_w = max_width;
    int disp_h = (int)(disp_w / aspect / 2.0f);
    
    if (disp_h > max_height) {
        disp_h = max_height;
        disp_w = (int)(disp_h * aspect * 2.0f);
    }
    
    if (disp_w < 1) disp_w = 1;
    if (disp_h < 1) disp_h = 1;
    
    /* ASCII gradient characters from dark to light */
    const char *gradient = " .:-=+*#%@";
    int grad_len = strlen(gradient);
    
    for (int y = 0; y < disp_h; y++) {
        for (int x = 0; x < disp_w; x++) {
            /* Use bilinear interpolation for smoother scaling */
            float fx = (disp_w > 1) ? (float)x * (img_w - 1) / (disp_w - 1) : 0;
            float fy = (disp_h > 1) ? (float)y * (img_h - 1) / (disp_h - 1) : 0;
            
            int r, g, b;
            get_pixel_bilinear(pixels, img_w, img_h, channels, fx, fy, &r, &g, &b);
            
            /* Calculate brightness for character selection */
            int brightness = (r * 299 + g * 587 + b * 114) / 1000;
            int char_idx = brightness * (grad_len - 1) / 255;
            
            /* Get ANSI 256 color */
            int color = rgb_to_ansi256(r, g, b);
            
            /* Print colored character */
            printf("\033[38;5;%dm%c", color, gradient[char_idx]);
        }
        printf("\033[0m\n");
    }
    
    return 0;
}

/* Display image using block characters (higher resolution than ASCII) */
static int display_blocks(const unsigned char *pixels, int img_w, int img_h,
                          int channels, int max_width, int max_height) {
    /* Using upper half block character, we can display 2 vertical pixels per character */
    float aspect = (float)img_w / (float)img_h;
    int disp_w = max_width;
    int disp_h = (int)(disp_w / aspect);
    
    if (disp_h > max_height * 2) {
        disp_h = max_height * 2;
        disp_w = (int)(disp_h * aspect);
    }
    
    if (disp_w < 1) disp_w = 1;
    if (disp_h < 2) disp_h = 2;
    
    /* Make height even for block pairing */
    disp_h = (disp_h / 2) * 2;
    
    for (int y = 0; y < disp_h; y += 2) {
        for (int x = 0; x < disp_w; x++) {
            /* Use bilinear interpolation for smoother scaling */
            float fx = (float)x * (img_w - 1) / (disp_w - 1);
            float fy_top = (float)y * (img_h - 1) / (disp_h - 1);
            float fy_bot = (float)(y + 1) * (img_h - 1) / (disp_h - 1);
            
            int r_top, g_top, b_top;
            int r_bot, g_bot, b_bot;
            
            get_pixel_bilinear(pixels, img_w, img_h, channels, fx, fy_top, &r_top, &g_top, &b_top);
            get_pixel_bilinear(pixels, img_w, img_h, channels, fx, fy_bot, &r_bot, &g_bot, &b_bot);
            
            /* Use true color (24-bit) escape sequences */
            /* Upper half block: foreground = top color, background = bottom color */
            printf("\033[38;2;%d;%d;%dm\033[48;2;%d;%d;%dm▀",
                   r_top, g_top, b_top, r_bot, g_bot, b_bot);
        }
        printf("\033[0m\n");
    }
    
    return 0;
}

/* Display image using Sixel graphics */
static int display_sixel(const unsigned char *pixels, int img_w, int img_h,
                         int channels, int max_width, int max_height) {
    /* Calculate scaled dimensions */
    float aspect = (float)img_w / (float)img_h;
    int disp_w = max_width * 8;  /* Approximate pixels per character */
    int disp_h = (int)(disp_w / aspect);
    
    if (disp_h > max_height * 16) {
        disp_h = max_height * 16;
        disp_w = (int)(disp_h * aspect);
    }
    
    /* Limit size for performance */
    if (disp_w > 800) {
        disp_w = 800;
        disp_h = (int)(disp_w / aspect);
    }
    
    /* Start Sixel sequence */
    printf("\033Pq");
    
    /* Define color palette (simplified - use 16 colors) */
    for (int i = 0; i < 16; i++) {
        int r = ((i & 1) ? 50 : 0) + ((i & 8) ? 50 : 0);
        int g = ((i & 2) ? 50 : 0) + ((i & 8) ? 50 : 0);
        int b = ((i & 4) ? 50 : 0) + ((i & 8) ? 50 : 0);
        printf("#%d;2;%d;%d;%d", i, r, g, b);
    }
    
    /* Output sixel data row by row (6 pixels per sixel row) */
    for (int y = 0; y < disp_h; y += 6) {
        for (int color = 0; color < 16; color++) {
            int has_color = 0;
            
            for (int x = 0; x < disp_w; x++) {
                int sixel = 0;
                
                for (int dy = 0; dy < 6 && (y + dy) < disp_h; dy++) {
                    int img_x = x * img_w / disp_w;
                    int img_y = (y + dy) * img_h / disp_h;
                    int idx = (img_y * img_w + img_x) * channels;
                    
                    int r = pixels[idx];
                    int g = channels > 1 ? pixels[idx + 1] : r;
                    int b = channels > 2 ? pixels[idx + 2] : r;
                    
                    /* Map to 16 color palette */
                    int pc = ((r > 127) ? 1 : 0) | ((g > 127) ? 2 : 0) | 
                             ((b > 127) ? 4 : 0) | ((r > 64 || g > 64 || b > 64) ? 8 : 0);
                    
                    if (pc == color) {
                        sixel |= (1 << dy);
                    }
                }
                
                if (sixel) has_color = 1;
            }
            
            if (has_color) {
                printf("#%d", color);
                for (int x = 0; x < disp_w; x++) {
                    int sixel = 0;
                    
                    for (int dy = 0; dy < 6 && (y + dy) < disp_h; dy++) {
                        int img_x = x * img_w / disp_w;
                        int img_y = (y + dy) * img_h / disp_h;
                        int idx = (img_y * img_w + img_x) * channels;
                        
                        int r = pixels[idx];
                        int g = channels > 1 ? pixels[idx + 1] : r;
                        int b = channels > 2 ? pixels[idx + 2] : r;
                        
                        int pc = ((r > 127) ? 1 : 0) | ((g > 127) ? 2 : 0) | 
                                 ((b > 127) ? 4 : 0) | ((r > 64 || g > 64 || b > 64) ? 8 : 0);
                        
                        if (pc == color) {
                            sixel |= (1 << dy);
                        }
                    }
                    
                    putchar(sixel + 63);
                }
                putchar('$');  /* Carriage return */
            }
        }
        putchar('-');  /* New line */
    }
    
    /* End Sixel sequence */
    printf("\033\\");
    fflush(stdout);
    
    return 0;
}

static void print_usage(const char *prog) {
    fprintf(stderr, "Usage: %s [options] <image_file>\n", prog);
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  -m <mode>    Display mode: iterm2, blocks, ascii, sixel (default: blocks)\n");
    fprintf(stderr, "  -w <width>   Maximum width in characters (default: auto)\n");
    fprintf(stderr, "  -h <height>  Maximum height in characters (default: auto)\n");
    fprintf(stderr, "  -i           Show image info only\n");
    fprintf(stderr, "  --help       Show this help message\n");
    fprintf(stderr, "\nEnvironment variables:\n");
    fprintf(stderr, "  IMGCAT_COLS  Set terminal width (e.g., export IMGCAT_COLS=160)\n");
    fprintf(stderr, "  IMGCAT_ROWS  Set terminal height (e.g., export IMGCAT_ROWS=50)\n");
    fprintf(stderr, "\nSupported formats: JPEG, PNG, BMP, GIF, TGA, PSD, HDR, PIC, PNM\n");
    fprintf(stderr, "\nDisplay modes:\n");
    fprintf(stderr, "  iterm2  - iTerm2/Konsole inline image protocol (best quality)\n");
    fprintf(stderr, "  blocks  - Unicode block characters with true color (good quality)\n");
    fprintf(stderr, "  ascii   - Colored ASCII art (works everywhere)\n");
    fprintf(stderr, "  sixel   - Sixel graphics (for compatible terminals)\n");
}

int main(int argc, char *argv[]) {
    const char *filename = NULL;
    const char *mode = "blocks";
    int max_width = 0;
    int max_height = 0;
    int info_only = 0;
    
    /* Parse arguments */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "-m") == 0 && i + 1 < argc) {
            mode = argv[++i];
        } else if (strcmp(argv[i], "-w") == 0 && i + 1 < argc) {
            max_width = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-h") == 0 && i + 1 < argc) {
            max_height = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-i") == 0) {
            info_only = 1;
        } else if (argv[i][0] != '-') {
            filename = argv[i];
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }
    
    if (!filename) {
        fprintf(stderr, "Error: No image file specified\n");
        print_usage(argv[0]);
        return 1;
    }
    
    /* Get terminal size if not specified */
    int term_cols, term_rows;
    get_terminal_size(&term_cols, &term_rows);
    
    if (max_width <= 0) max_width = term_cols;
    if (max_height <= 0) max_height = term_rows - 2;
    
    /* Read the file */
    size_t file_size;
    unsigned char *file_data = read_file(filename, &file_size);
    if (!file_data) {
        return 1;
    }
    
    /* Decode image */
    int img_w, img_h, channels;
    unsigned char *pixels = stbi_load_from_memory(file_data, file_size, 
                                                   &img_w, &img_h, &channels, 0);
    if (!pixels) {
        fprintf(stderr, "Error: Failed to decode image '%s': %s\n", 
                filename, stbi_failure_reason());
        free(file_data);
        return 1;
    }
    
    /* Show info */
    if (info_only) {
        printf("File: %s\n", filename);
        printf("Size: %zu bytes\n", file_size);
        printf("Dimensions: %dx%d\n", img_w, img_h);
        printf("Channels: %d\n", channels);
        stbi_image_free(pixels);
        free(file_data);
        return 0;
    }
    
    /* Display image based on mode */
    int result = 0;
    if (strcmp(mode, "iterm2") == 0) {
        result = display_iterm2(filename, file_data, file_size, max_width, 0);
    } else if (strcmp(mode, "blocks") == 0) {
        result = display_blocks(pixels, img_w, img_h, channels, max_width, max_height);
    } else if (strcmp(mode, "ascii") == 0) {
        result = display_ascii(pixels, img_w, img_h, channels, max_width, max_height);
    } else if (strcmp(mode, "sixel") == 0) {
        result = display_sixel(pixels, img_w, img_h, channels, max_width, max_height);
    } else {
        fprintf(stderr, "Error: Unknown display mode '%s'\n", mode);
        result = 1;
    }
    
    stbi_image_free(pixels);
    free(file_data);
    
    return result;
}
