/*
 * FILE: charger_logic.c
 * PROJECT: Universal Digital Charger & LBP v9.12
 * DESCRIPTION: Алгоритмы заряда (CC/CV), десульфатации, ЛБП и разряда.
 */

#include "config.h"
#include "charger_logic.h"
#include "measurements.h"

// --- Состояние процессов ---
static charge_phase_t current_phase = PHASE_IDLE;
static int16 pwm_accumulator = 0; // Накопитель для плавного изменения ШИМ

// --- Инициализация режима (вызывается при смене режима пользователем) ---
void init_active_mode(void) {
    all_off();
    current_phase = PHASE_SOFT_START;
    pwm_accumulator = 0;
    ah_total = 0; // Сброс счетчика емкости
}

// --- Главный диспетчер алгоритмов (вызывается в main каждые 1мс) ---
void run_active_algorithm(void) {
    
    // Защита: если АКБ отключена — гасим всё
    if (!sys_flags.akb_connected && current_mode != MODE_LBP) {
        all_off();
        current_phase = PHASE_IDLE;
        return;
    }

    switch (current_mode) {
        case MODE_CHARGE:    algorithm_charge_standard(); break;
        case MODE_DESULF:    algorithm_desulfation();     break;
        case MODE_LBP:       algorithm_lbp_stabilizer();  break;
        case MODE_DISCHARGE: algorithm_discharge_test();  break;
        case MODE_IN_RES:    // Логика внутри measurements.c
            break;
    }

    // Ограничение записи в регистры ШИМ (10-бит: 0-1023)
    if (pwm_duty_ch > 1020) pwm_duty_ch = 1020;
    if (pwm_duty_dis > 1020) pwm_duty_dis = 1020;
    
    // Обновление аппаратных регистров ШИМ
    set_pwm1_duty(pwm_duty_ch);
    set_pwm2_duty(pwm_duty_dis);
}

// --- 1. СТАНДАРТНЫЙ ЗАРЯД (4 стадии: Soft -> CC -> CV -> Float) ---
void algorithm_charge_standard(void) {
    CHARGE_ON;
    DISCHARGE_OFF;

    switch (current_phase) {
        case PHASE_SOFT_START:
            // Ограничиваем ток на уровне 0.05C до достижения 12В
            if (i_bat_ma < (battery_cap * 5)) pwm_duty_ch++;
            else pwm_duty_ch--;
            
            if (v_bat_mv > 12000) current_phase = PHASE_BULK_CC;
            break;

        case PHASE_BULK_CC:
            // Основной заряд: держим ток 0.1C (например, 6А для 60Ач)
            if (i_bat_ma < (battery_cap * 10)) pwm_duty_ch++;
            if (i_bat_ma > (battery_cap * 10)) pwm_duty_ch--;
            
            if (v_bat_mv >= v_target_max) current_phase = PHASE_ABSORP_CV;
            break;

        case PHASE_ABSORP_CV:
            // Дозаряд: держим напряжение V_max, ток будет падать сам
            if (v_bat_mv < v_target_max) pwm_duty_ch++;
            if (v_bat_mv > v_target_max) pwm_duty_ch--;
            
            // Если ток упал ниже 0.02C — заряжено
            if (i_bat_ma < (battery_cap * 2)) current_phase = PHASE_FLOAT;
            break;

        case PHASE_FLOAT:
            // Буферный режим: держим 13.6В малым током
            if (v_bat_mv < 13600) pwm_duty_ch++;
            if (v_bat_mv > 13600) pwm_duty_ch--;
            break;
    }
}

// --- 2. ДЕСУЛЬФАТАЦИЯ ("Качели": 10с заряд / 5с разряд) ---
void algorithm_desulfation(void) {
    static int16 cycle_timer = 0;
    
    if (++cycle_timer < 10000) { // Первые 10 секунд - Заряд
        CHARGE_ON; DISCHARGE_OFF;
        if (v_bat_mv < v_target_max) pwm_duty_ch++;
        else pwm_duty_ch--;
    } 
    else if (cycle_timer < 15000) { // Следующие 5 секунд - Разряд
        CHARGE_OFF; DISCHARGE_ON;
        pwm_duty_ch = 0;
        if (i_bat_ma < (battery_cap * 5)) pwm_duty_dis++; // Разряд током 0.05C
        else pwm_duty_dis--;
    } 
    else {
        cycle_timer = 0; // Сброс цикла
    }
}

// --- 3. ЛАБОРАТОРНЫЙ БП (Стабилизация U с ограничением I) ---
void algorithm_lbp_stabilizer(void) {
    CHARGE_ON;
    DISCHARGE_OFF;

    // Приоритет ограничения тока над напряжением
    if (i_bat_ma > i_target_max) {
        pwm_duty_ch--; // Снижаем ток
    } else {
        // Если ток в норме — стабилизируем напряжение
        if (v_bat_mv < v_target_max) pwm_duty_ch++;
        if (v_bat_mv > v_target_max) pwm_duty_ch--;
    }
}

// --- 4. ТЕСТ РАЗРЯДА (До критического порога) ---
void algorithm_discharge_test(void) {
    CHARGE_OFF;
    DISCHARGE_ON;

    if (v_bat_mv > 10500) { // Разряд до 10.5В
        if (i_bat_ma < (battery_cap * 10)) pwm_duty_dis++;
        else pwm_duty_dis--;
    } else {
        all_off(); // Тест окончен
        current_phase = PHASE_DONE;
    }
}