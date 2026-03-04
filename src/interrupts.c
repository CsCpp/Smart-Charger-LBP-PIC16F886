/*
 * FILE: interrupts.c
 * PROJECT: Smart Charger & LBP v9.12
 * DESCRIPTION: Низкоуровневая обработка прерываний Таймера 0 и Порта B.
 */

#include "config.h"

// --- Прерывание Таймера 0 (Системный тик 1мс) ---
#INT_TIMER0
void isr_system_ms_tick(void) {
    // 1. Управление программным ШИМ (если не используется аппаратный CCP)
    // Здесь реализуется мягкое переключение ключей для защиты от бросков
    
    // 2. Сбор данных АЦП (вызов функции из модуля measurements)
    adc_collect_samples(); 

    // 3. Системные флаги времени
    sys_flags.flag_ms_tick = TRUE;
    
    // 4. Инкремент счетчика для UART (отправка раз в 500мс)
    static int16 uart_timer = 0;
    if (++uart_timer >= 500) {
        sys_flags.flag_uart_ready = TRUE;
        uart_timer = 0;
    }

    set_timer0(131); // Перезапуск таймера для получения 1мс при 8МГц
}

// --- Прерывание по изменению состояния Порта B (Энкодер и кнопки) ---
#INT_RB
void isr_user_interface(void) {
    int8 port_state;
    
    // Чтение порта для сброса условия несоответствия (mismatch condition)
    port_state = PORTB; 
    
    // Выставляем флаг нажатия кнопки или поворота
    sys_flags.flag_btn_pressed = TRUE;
    
    // Сбрасываем флаг прерывания
    clear_interrupt(INT_RB);
}