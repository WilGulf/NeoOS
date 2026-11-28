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

#ifndef KEYBOARD_H
#define KEYBOARD_H

#include "../../include/stdint.h"

#define KEYBOARD_BUFFER_SIZE 1024

#define KEYBOARD_KEY_TRUE 1
#define KEYBOARD_KEY_FALSE 0

#define MODIFIER_SHIFT 0B00000001
#define MODIFIER_CTRL  0B00000010
#define MODIFIER_ALT   0B00000100

extern struct keyboard *active_keyboard;

typedef int KEYBOARD_KEY_STATE;
typedef int (*KEYBOARD_INIT_FUNCTION)();

struct process;

struct keyboard {
    KEYBOARD_INIT_FUNCTION init;
    char name[20];

    KEYBOARD_KEY_STATE lshift_state;
    KEYBOARD_KEY_STATE rshift_state;
    KEYBOARD_KEY_STATE lctrl_state;
    KEYBOARD_KEY_STATE lalt_state;
    
    KEYBOARD_KEY_STATE capslock_state;

    char buffer[KEYBOARD_BUFFER_SIZE];
    int buffer_tail;
    int buffer_head;

    struct keyboard *next;
};

void keyboard_init();

void keyboard_backspace(struct keyboard *keyboard);

KEYBOARD_KEY_STATE keyboard_get_capslock(struct keyboard *keyboard);

void keyboard_set_capslock(struct keyboard *keyboard, KEYBOARD_KEY_STATE state);

void keyboard_push(struct keyboard *keyboard, char c);
char keyboard_pop(struct keyboard *keyboard);
int keyboard_insert(struct keyboard *keyboard);

void keyboard_set_active(struct keyboard *keyboard);

#endif