#!/usr/bin/env python3
import argparse
from pathlib import Path
import shutil


def replace_once(path, old, new):
    text = path.read_text()
    if text.count(old) != 1:
        raise RuntimeError(f"Unexpected upstream content: {path}")
    path.write_text(text.replace(old, new, 1))


def prepare(source, stage, integrated):
    # 元の上流作業ツリーは変更しない。
    shutil.copytree(source, stage, ignore=shutil.ignore_patterns('.git'))
    sdk = stage / 'pico-keys-sdk'
    button = sdk / 'src/button.c'
    replace_once(button, '#include "button.h"', '#include "button.h"\n#include "presence.h"')
    # 物理承認の省略を許さず、要求後の新規操作を要求する。
    replace_once(button, '''    if (button_timeout == 0 && !force_button_wait) {
        signal_emit(SIGNAL_USER_PRESENCE_COMPLETED);
        return 0;
    }
''', '')
    replace_once(button, '    bool button_pressed = picok_board_button_read();', '    keycore_presence_t presence = {0};\n    bool accepted = false;')
    text = button.read_text()
    start = text.index('    while (button_pressed == false && cancel_button == false) {')
    end = text.index('    led_set_mode(led_mode);', start)
    replace_once(button, text[start:end], '''    while (!accepted && !cancel_button) {
        execute_tasks();
        uint32_t now = board_millis();
        if (now - start_button >= button_timeout) {
            timeout = true;
            break;
        }
        if ((int32_t)(now - next_button_poll_ms) >= 0) {
            accepted = keycore_presence_step(&presence, picok_board_button_read(), now);
            next_button_poll_ms = now + button_poll_interval_ms;
        }
    }
''')
    replace_once(button, 'int button_wait(void) {', 'int button_wait(void) {\n    if (req_button_pending) { return 2; }')
    usb = sdk / 'src/usb/usb.c'
    mask = 'PHY_USB_ITF_HID | PHY_USB_ITF_KB' if integrated else 'PHY_USB_ITF_HID'
    replace_once(usb, '\n#ifdef USB_ITF_HID\n    ITF_HID_TOTAL = 0;', f'\n    enabled_usb_itf = {mask};\n#ifdef USB_ITF_HID\n    ITF_HID_TOTAL = 0;')
    hid = sdk / 'src/usb/hid/hid.c'
    # 上流のOTP等によるキーボード文字列出力を止める。
    replace_once(hid, 'static void send_hid_report(uint8_t report_id) {', 'static void send_hid_report(uint8_t report_id) {\n    (void) report_id;\n    return;')
    cmake = stage / 'CMakeLists.txt'
    with cmake.open('a') as f:
        f.write('\n# KeyCore integration\n')
        f.write('target_include_directories(pico_fido PRIVATE "${KEYCORE_ROOT}/auth")\n')
        if integrated:
            f.write('target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/examples/pico/keyboard.cpp")\n')
            f.write('target_include_directories(pico_fido PRIVATE "${KEYCORE_ROOT}/include"\n')
            for name in ('debounce','keyboard_hid','layer','tap_hold','mod_tap','layer_tap'):
                f.write(f'    "${{KEYCORE_ROOT}}/modules/{name}"\n')
            f.write(')\n')
    if integrated:
        main = sdk / 'src/main.c'
        replace_once(main, 'void execute_tasks(void);', 'extern void keycore_keyboard_task(void);\nvoid execute_tasks(void);')
        replace_once(main, '    tud_task(); // tinyusb device task', '    tud_task(); // tinyusb device task\n    keycore_keyboard_task();')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('source', type=Path)
    parser.add_argument('stage', type=Path)
    parser.add_argument('mode', choices=('minimal','integrated'))
    args = parser.parse_args()
    prepare(args.source, args.stage, args.mode == 'integrated')
