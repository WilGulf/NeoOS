/*
 *
 * Copyright (C) 2026 Daniel McCarthy <daniel@dragonzap.com>
  * This file is drerived from the PeachOS Kernel (github.com/nibblebits/PeachOS).
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2 as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License version 2 for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <https://www.gnu.org/licenses/>.
 * 
 * See NOTICE for the full list of GPL-derived files in this project.
 */

#include "keyboard.h"

#include "../../include/status.h"
#include "../../task/process.h"
#include "../../task/task.h"
#include "ps2.h"

struct keyboard *active_keyboard = NULL;

static struct keyboard *keyboard_list_head = 0;
static struct keyboard *keyboard_list_last = 0;

int keyboard_insert(struct keyboard *keyboard);

void keyboard_init() {
    keyboard_insert(ps2_init());
}

int keyboard_insert(struct keyboard *keyboard) {
    int res = 0;
    if (keyboard->init == 0) {
        res = -ERROR_INVALID_ARG;
        goto out;
    }

    if (keyboard_list_last) {
        keyboard_list_last->next = keyboard;
        keyboard_list_last = keyboard;
    } else {
        keyboard_list_head = keyboard;
        keyboard_list_last = keyboard;
    }

    res = keyboard->init();
out:
    return res;
}

static int keyboard_get_tail_index(struct keyboard *keyboard) {
    return keyboard->buffer_tail % sizeof(keyboard->buffer);
}

void keyboard_backspace(struct keyboard *keyboard) {
    keyboard->buffer_tail -= 1;
    int real_index = keyboard_get_tail_index(keyboard);
    keyboard->buffer[real_index] = 0x00;
}

void keyboard_set_capslock(struct keyboard *keyboard, KEYBOARD_KEY_STATE state) {
    keyboard->capslock_state = state;
}

KEYBOARD_KEY_STATE keyboard_get_capslock(struct keyboard *keyboard) {
    return keyboard->capslock_state;
}

void keyboard_push(struct keyboard *keyboard, char c) {
    int real_index = keyboard_get_tail_index(keyboard);
    keyboard->buffer[real_index] = c;
    keyboard->buffer_tail++;
}

char keyboard_pop(struct keyboard *keyboard) {
    int real_index = keyboard->buffer_head % sizeof(keyboard->buffer);
    char c = keyboard->buffer[real_index];
    if (c == 0x00) {
        return 0;
    }

    keyboard->buffer[real_index] = 0x00;
    keyboard->buffer_head++;

    return c;
}

void keyboard_set_active(struct keyboard *keyboard) {
    active_keyboard = keyboard;
}