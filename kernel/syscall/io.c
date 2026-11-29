#include "io.h"
#include "promise.h"
#include "privilege.h"

#include "../task/task.h"
#include "../drivers/keyboard/keyboard.h"
#include "../drivers/io/fb/console.h"
#include "../drivers/io/io.h"
#include "../kernel.h"

void *isr80h_command4_print(struct interrupt_frame *frame) {
    int res = check_process_promise(task_current()->process, PROMISE_FB);
    res = check_allowed_with_privilege(task_current()->process, PRIVILEGE_PRINT);
    if (res != true) {
        return 0;
    }

    void *user_space_msg_buffer = task_get_stack_item(task_current(), 0);
    char buf[1024];
    copy_string_from_task(task_current(), user_space_msg_buffer, buf, sizeof(buf));
    console_writer(buf);
    return 0;
}

void *isr80h_command5_putchar(struct interrupt_frame *frame) {
    int res = check_process_promise(task_current()->process, PROMISE_FB);
    res = check_allowed_with_privilege(task_current()->process, PRIVILEGE_PRINT);
    if (res != true) {
        return 0;
    }
    
    char c = (char)(int)task_get_stack_item(task_current(), 0);
    putc(c);
    return 0;
}

void *isr80h_command6_fb_clear(struct interrupt_frame *frame) {
    int res = check_process_promise(task_current()->process, PROMISE_FB);
    res = check_allowed_with_privilege(task_current()->process, PRIVILEGE_CLEAR);
    if (res != true) {
        return 0;
    }

    console_clear(true);
    return 0;
}

void *isr80h_command7_getkey(struct interrupt_frame *frame) {
    int res = check_process_promise(task_current()->process, PROMISE_INPUT);
    res = check_allowed_with_privilege(task_current()->process, PRIVILEGE_KEYBOARD);
    if (res != true) {
        return 0;
    }

    char c = keyboard_pop(active_keyboard);
    return (void *)(int)c;
}