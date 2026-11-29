#include "fb.h"
#include "color.h"

#include "../graphics/graphics.h"

#include "../../../include/status.h"
#include "../../../include/stdint.h"
#include "../../../include/util.h"
#include "../../../memory/kheap.h"

int cols = 0;
int rows = 0;

int pos_x = 0;
int pos_y = 0;

kbool cursor_enabled = true;
kbool cursor_visible = true;

struct fb_pixel curr_fg;
struct fb_pixel curr_bg;

uint32_t font_h = 0;

struct console_cell {
    char c;
    struct fb_pixel fg;
    struct fb_pixel bg;
    kbool dirty;
};

struct console_cell *console_buffer = NULL;
int console_buffer_size = 0;

void console_cursor_tick(void);

int console_init(void) {
    if (console_buffer) {
        kfree(console_buffer);
    }

    uint32_t res_h = get_resolution_height();
    uint32_t res_w = get_resolution_width();

    font_h = get_font_height();
    uint32_t font_w = get_font_width();

    if (!res_h || !res_w || !font_h || !font_w) {
        return -ERROR_IO;
    }

    cols = res_w / font_w;
    rows = res_h / font_h;

    curr_fg = color_white;
    curr_bg = color_black;

    console_buffer_size = cols * rows;
    console_buffer = kzalloc(sizeof(struct console_cell) * console_buffer_size);
    if (!console_buffer) {
        return -ERROR_NO_MEM;
    }
    
    for (int i = 0; i < console_buffer_size; i++) {
        struct console_cell *cell = &console_buffer[i];
        cell->c = ' ';
        cell->fg = color_white;
        cell->bg = color_black;
    }
    
    return 0;
}

void console_refresh(void) {    
    for (int i = 0; i < console_buffer_size; i++) {
        struct console_cell *cell = &console_buffer[i];
        if (cell->dirty) {
            fb_write_cell(cell->c, i % cols, i / cols, false, cell->fg, cell->bg);
            cell->dirty = false;
        }
    }

    graphics_refresh();
}

void console_cursor_tick(void) {
    if (!cursor_enabled) {
        return;
    }

    if (cursor_visible) {
        struct console_cell *cell = &console_buffer[pos_y * cols + pos_x];
        fb_write_cell(cell->c, pos_x, pos_y, true, cell->fg, cell->bg);
    } else {
        fb_write_cell('_', pos_x, pos_y, true, curr_fg, curr_bg);
    }

    cursor_visible = !cursor_visible;
}

void console_clear(kbool refresh) {
    for (int i = 0; i < console_buffer_size; i++) {
        struct console_cell *cell = &console_buffer[i];
        if (cell->c != ' ') {
            cell->dirty = true;
        }
        cell->c = ' ';
    }

    pos_x = 0;
    pos_y = 0;

    if (refresh) {
        console_refresh();
    }
}

void console_scroll(kbool refresh) {
    for (int y = 1; y < rows; y++) {
        for (int x = 0; x < cols; x++) {
            struct console_cell *scell = &console_buffer[y * cols + x];
            struct console_cell *tcell = &console_buffer[(y - 1) * cols + x];
            if (scell->c != tcell->c) {
                tcell->dirty = true;
            }

            tcell->c = scell->c;
            tcell->fg = scell->fg;
            tcell->bg = scell->bg;
        }
    }

    for (int x = 0; x < cols; x++) {
        struct console_cell *cell = &console_buffer[(rows - 1) * cols + x];
        if (cell->c != ' ') {
            cell->dirty = true;
        }

        cell->c = ' ';
        cell->fg = curr_fg;
        cell->bg = curr_bg;
    }

    if (refresh) {
        console_refresh();
    }
}

void console_new_line(kbool refresh) {
    pos_x = 0;
    pos_y++;

    if (pos_y >= rows) {
        console_scroll(refresh);
        pos_y = rows - 1;
    }
}

void console_backspace(kbool refresh) {
    if (pos_x == 0) {
        if (pos_y == 0) {
            return;
        }
    }

    pos_x--;
    
    struct console_cell *cell = &console_buffer[pos_y * cols + pos_x];
    cell->c = ' ';
    cell->dirty = true;

    if (pos_x == 0) {
        pos_y--;
    }

    if (refresh) {
        console_refresh();
    }
}

void console_putc(char c, kbool refresh) {
    if (c == '\n') {
        console_new_line(refresh);
        return;
    }

    if (c == 0x08) {
        console_backspace(refresh);
        return;
    }

    struct console_cell *cell = &console_buffer[pos_y * cols + pos_x];
    cell->c = c;
    cell->fg = curr_fg;
    cell->bg = curr_bg;
    cell->dirty = true;

    pos_x++;

    if (pos_x >= cols) {
        console_scroll(false);
        pos_y++;
        pos_x = 0;
    }

    if (refresh) {
        console_refresh();
    }
}

void process_coloring(int number) {
    switch (number) {
        case 0:
            // Reset
            curr_fg = color_white;
            curr_bg = color_black;
            break;
        case 30:
            // Black
            curr_fg = color_black;
            break;
        case 31:
            // Red
            curr_fg = color_red;
            break;
        case 32:
            // Green
            curr_fg = color_green;
            break;
        case 33:
            // Yellow
            curr_fg = color_yellow;
            break;
        case 34:
            // Blue
            curr_fg = color_blue;
            break;
        case 35:
            // Magenta
            curr_fg = color_magenta;
            break;
        case 36:
            // Cyan
            curr_fg = color_cyan;
            break;
        case 37:
            // White
            curr_fg = color_white;
            break;
        case 39:
            // Reset
            curr_fg = color_white;
            break;

        case 40:
            // Black
            curr_bg = color_black;
            break;
        case 41:
            // Red
            curr_bg = color_red;
            break;
        case 42:
            // Green
            curr_bg = color_green;
            break;
        case 43:
            // Yellow
            curr_bg = color_yellow;
            break;
        case 44:
            // Blue
            curr_bg = color_blue;
            break;
        case 45:
            // Magenta
            curr_bg = color_magenta;
            break;
        case 46:
            // Cyan
            curr_bg = color_cyan;
            break;
        case 47:
            // White
            curr_bg = color_white;
            break;
        case 49:
            // Reset
            curr_bg = color_black;
            break;
        default:
            break;
    }
}

void process_esc(uint8_t *params, int n, char type) {
    switch (type) {
        case 'm': {
            for (int i = 0; i < n; i++) {
                process_coloring(params[i]);
            }
            
            break;
        }

        case 'H': {
            if (!n) {
                pos_x = 0;
                pos_y = 0;
            } else if (n >= 2) {
                pos_y = params[0] * cols;
                pos_x = params[1];
            }

            break;
        }

        case 'A': {
            //fb_move_cursor(pos - (80 * params[0]));
            break;
        }

        case 'B': {
            //fb_move_cursor(pos + (80 * params[0]));
            break;
        }

        case 'C': {
            //fb_move_cursor(pos + params[0]);
            break;
        }

        case 'D': {
            //fb_move_cursor(pos - params[0]);
            break;
        }

        case 'E': {
            //fb_move_cursor((uint16_t)params[0] * 80);
            break;
        }

        case 'J': {
            if (params[0] == 2) {
                console_clear(false);
            }

            break;
        }

        case 'c': {
            switch (params[0]) {
                case 0:
                    //fb_disable_cursor();
                    break;
                case 1:
                    //fb_enable_cursor();
                    break;
            }
        }
    }
}

int console_writer(char *buf) {
    unsigned char *bytes = (unsigned char *)buf;

    int i = 0;
    while (bytes[i] != 0) {
        if (bytes[i] == '\n') {
            console_putc('\n', false);
            i++;
        } else if (bytes[i] == '\0') {
            break;
        } else if (bytes[i] == '\033') {
            if (bytes[i + 1] == '[') {
                uint8_t params[8];
                int total_params = 0;
                char param_type = 0x00;

                i += 2;
                int last = i;
                while (bytes[i]) {
                    if (bytes[i] == ';' || !char_is_digit(bytes[i])) {
                        int len = i - last;
                        char formatting[8];
                        strncpy(formatting, bytes + last, len < 7 ? len : 7);
                        formatting[len < 7 ? len : 7] = 0x00;

                        params[total_params] = atoi(formatting);
                        total_params++;

                        last = i + 1;

                        if (bytes[i] != ';' || total_params >= 7) {
                            if (total_params) {
                                param_type = bytes[i];
                                process_esc(params, total_params, param_type);
                            }

                            i++;
                            break;
                        }
                    }

                    i++;
                }
            }
        } else {
            console_putc(bytes[i], false);
            i++;
        }
    }

    console_refresh();

    return 0;
}