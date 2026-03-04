/*
 * FILE: main.c
 * PROJECT: Universal Digital Charger & LBP v9.12
 * DESCRIPTION: Точка входа, главный цикл и диспетчер задач.
 */

#include "config.h"          // Конфигурация пинов и режимов
#include "lcd_i2c.h"         // Драйвер дисплея
#include "measurements.h"    // Математика АЦП и калибровка
#include "charger_logic.h"   // Алгоритмы заряда/разряда
#include "ui_manager.h"      // Меню и энкодер
#include "uart_bus.h"        // Связь с ПК

// Глобальные структуры (объявлены в config.h)
system_flags_t sys_flags;
dev_mode_t current_device_mode = MODE_CHARGE;

// Включаем обработчики прерываний из отдельного файла
#include "interrupts.c"

// --- Инициализация периферии МК ---
void mcu_setup(void) {
    // Настройка портов (Направления заданы в config.h через TRIS)
    set_tris_a(0b00110011); // RA0, RA1, RA4, RA5 - входы
    set_tris_b(0b00011110); // RB1, RB2, RB3, RB4 - входы (Энкодер)
    
    // Настройка АЦП
    setup_adc_ports(sAN0 | sAN1 | sAN4);
    setup_adc(ADC_CLOCK_INTERNAL);
    
    // Настройка Таймеров
    // Timer0: Системный тик 1мс (при 8МГц и делители 8)
    setup_timer_0(RTCC_INTERNAL | RTCC_DIV_8);
    set_timer0(131); // Смещение для ровно 1мс
    
    // Настройка ШИМ (CCP1 и CCP2)
    setup_timer_2(T2_DIV_BY_1, 255, 1); // Частота ~7.8кГц
    setup_ccp1(CCP_PWM);
    setup_ccp2(CCP_PWM);
    
    // Разрешение прерываний
    enable_interrupts(INT_TIMER0);
    enable_interrupts(INT_RB); // Прерывание по порту B (Энкодер)
    enable_interrupts(GLOBAL);
    
    // Гасим всё силовое при старте
    CHARGE_OFF;
    DISCHARGE_OFF;
    VENT_OFF;
}

// --- Главная функция ---
void main(void) {
    
    mcu_setup();            // Настройка железа
    uart_init();            // Связь с ПК (115200)
    lcd_init();             // Дисплей I2C
    load_settings_eeprom(); // Загрузка калибровок и лимитов
    
    lcd_xy(1, 1);
    lcd_putstr("System Ready");
    delay_ms(1000);
    lcd_clear();

    // Главный бесконечный цикл
    while (TRUE) {
        
        // 1. Обработка данных АЦП (раз в секунду или по готовности)
        if (sys_flags.flag_data_ready) {
            calculate_averages();     // Усреднение V, I, T
            check_safety_limits();    // Проверка на КЗ и перегрев
            sys_flags.flag_data_ready = FALSE;
        }

        // 2. Логика работы (выполняется раз в 1 мс или в свободное время)
        if (sys_flags.flag_ms_tick) {
            run_active_algorithm();   // Заряд / Разряд / ЛБП
            sys_flags.flag_ms_tick = FALSE;
        }

        // 3. Интерфейс пользователя
        if (sys_flags.flag_btn_pressed) {
            process_ui_navigation();  // Реакция на энкодер/кнопку
            sys_flags.flag_btn_pressed = FALSE;
        }

        // 4. Обновление экрана (не слишком часто, чтобы не мерцал)
        if (get_display_update_tick()) {
            refresh_display();
            send_telemetry_uart();    // Отправка данных на ПК
        }
        
        // 5. Низкоуровневые задачи (UART Buffer и т.д.)
        uart_service();
    }
}