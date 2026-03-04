/*
 * FILE: ui_manager.c
 * PROJECT: Universal Digital Charger & LBP v9.12
 * DESCRIPTION: Управление меню, обработка энкодера и вывод на LCD.
 */

#include "config.h"
#include "ui_manager.h"
#include "lcd_i2c.h"
#include "measurements.h"

// --- Спецсимволы (загружаются в CGRAM LCD) ---
const int8 char_battery[] = {0x0E, 0x1B, 0x11, 0x1F, 0x1F, 0x1F, 0x1F, 0x00}; // Иконка АКБ
const int8 char_degree[]  = {0x07, 0x05, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00}; // Знак градуса

// --- Состояние меню ---
static int8 menu_index = 0;       // Текущий выбранный пункт
static int1 is_edit_mode = FALSE; // Флаг режима редактирования параметра

// --- Обработка ввода (Энкодер) ---
void process_ui_navigation(void) {
    int8 drive = 0; // Направление: 1 - вправо, -1 - влево

    // 1. Опрос состояния энкодера (Логика из encoder.c)
    drive = read_encoder_dir(); 
    
    if (drive != 0) {
        if (!is_edit_mode) {
            // Навигация по главному меню (смена режимов)
            int8 new_mode = (int8)current_device_mode + drive;
            if (new_mode > 7) new_mode = 0;
            if (new_mode < 0) new_mode = 7;
            current_device_mode = (dev_mode_t)new_mode;
        } else {
            // Изменение параметра внутри режима (ток, напряжение)
            adjust_current_parameter(drive);
        }
        sys_flags.flag_update_display = TRUE;
    }

    // 2. Обработка кнопки SET
    if (input(ENC_BTN_PIN) == 0) {
        delay_ms(50); // Антидребезг
        if (input(ENC_BTN_PIN) == 0) {
            is_edit_mode = !is_edit_mode; // Переключение между выбором и настройкой
            sys_flags.flag_update_display = TRUE;
            while(input(ENC_BTN_PIN) == 0); // Ждем отпускания
        }
    }
}

// --- Отрисовка основного экрана ---
void refresh_display(void) {
    char str_u[8], str_i[8];

    lcd_clear();
    
    // Строка 1: Режим и Состояние
    lcd_xy(1, 1);
    if (is_edit_mode) lcd_putc('>'); // Указатель редактирования
    lcd_putstr(MODE_STR[current_device_mode]);
    
    // Строка 2: V и A (используем стандартизированный формат)
    lcd_xy(1, 2);
    fmt_u16(v_bat_mv, 0, str_u);
    fmt_u16(i_bat_ma, 0, str_i);
    printf(lcd_putc, "%sV %sA", str_u, str_i);

    // Доп. инфо (Температура или Ah)
    lcd_xy(13, 2);
    printf(lcd_putc, "%2u", (temp_c_x10 / 10));
    lcd_send(0, 1); // Символ градуса из CGRAM
}

// --- Изменение параметров (Ток/Напряжение) ---
void adjust_current_parameter(int8 direction) {
    int16 step = (sys_flags.is_fast_mode) ? 100 : 10; // Ускорение при быстром вращении

    switch(current_device_mode) {
        case MODE_CHARGE:
            i_target_max += (direction * step);
            if (i_target_max > 10000) i_target_max = 10000;
            if (i_target_max < 100) i_target_max = 100;
            break;
            
        case MODE_LBP:
            v_target_max += (direction * step);
            if (v_target_max > 30000) v_target_max = 30000; // ЛБП до 30В
            break;
    }
}

// --- Загрузка иконок ---
void lcd_load_custom_chars(void) {
    int8 i;
    lcd_send(0x40, 0); // Установка адреса CGRAM (символ 0)
    for(i=0; i<8; i++) lcd_send(char_degree[i], 1);
    lcd_send(0x48, 0); // Символ 1
    for(i=0; i<8; i++) lcd_send(char_battery[i], 1);
}