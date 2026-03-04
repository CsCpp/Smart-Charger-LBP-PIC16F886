/*
 * FILE: measurements.c
 * PROJECT: Universal Digital Charger & LBP v9.12
 * DESCRIPTION: Обработка АЦП с использованием калибровок из EEPROM.
 */

#include "config.h"
#include "measurements.h"

// --- Глобальные переменные (Результаты) ---
volatile int16 v_bat_mv = 0;      // Текущее напряжение (мВ)
volatile int16 i_bat_ma = 0;      // Текущий ток (мА)
volatile int32 ah_total_ma = 0;   // Емкость (мАч)
volatile int16 temp_c_x10 = 0;    // Температура (0.1 C)

// --- Рабочие коэффициенты (Загружаются из EEPROM) ---
static int16 ee_v_calib = 166;    // Коэфф. делителя (Адрес 0x09)
static int8  ee_shunt_mom = 10;   // Шунт (Адрес 0x01)
static int16 ee_v_max_mv = 14400; // Лимит напряжения (Адрес 0x03)

// --- Накопители для усреднения ---
static int32 sum_u = 0;
static int32 sum_i = 0;
static int16 samples = 0;

/**
 * ЗАГРУЗКА НАСТРОЕК ИЗ EEPROM
 * Вызывается один раз в main.c перед запуском прерываний.
 */
void load_settings_from_eeprom(void) {
    // Проверка на "чистый" EEPROM (0xFF) - записываем дефолты
    if (read_eeprom(0x02) == 0xFF) {
        write_eeprom(0x01, 10);    // 10 мОм шунт
        write_eeprom(0x02, 60);    // 60 Ач емкость
        write_eeprom(0x03, 72);    // 14.4 В (72 * 200)
        write_eeprom(0x09, 166);   // Коэфф. вольтметра
    }

    // Чтение в рабочие переменные
    ee_shunt_mom = read_eeprom(0x01);
    battery_cap_ah = read_eeprom(0x02);
    ee_v_max_mv = (int16)read_eeprom(0x03) * 200; 
    ee_v_calib = read_eeprom(0x09);
    
    // Передаем лимит в логику заряда
    v_target_max = ee_v_max_mv;
}

/**
 * СБОР ДАННЫХ (Вызывается в прерывании TMR0)
 */
void adc_collect_samples(void) {
    set_adc_channel(PIN_ADC_V);
    delay_us(10); // Время стабилизации канала
    sum_u += read_adc();

    set_adc_channel(PIN_ADC_I_CH);
    delay_us(10);
    sum_i += read_adc();

    samples++;
    if (samples >= 1000) {
        sys_flags.flag_data_ready = TRUE;
    }
}

/**
 * РАСЧЕТ ФИЗИЧЕСКИХ ВЕЛИЧИН (Вызывается в main)
 * Использует загруженные коэффициенты.
 */
void calculate_averages(void) {
    int32 avg_u_raw, avg_i_raw;
    int32 v_drop_mv;

    if (samples == 0) return;

    // 1. Средние значения АЦП
    avg_u_raw = sum_u / samples;
    avg_i_raw = sum_i / samples;

    // 2. Расчет напряжения (U = ADC * k)
    // Учитываем ee_v_calib из EEPROM
    v_bat_mv = (int16)((avg_u_raw * ee_v_calib) / 10);

    // 3. Расчет тока
    // (Для примера: 1 единица АЦП = 10 мА, настройте под свой ОУ)
    i_bat_ma = (int16)(avg_i_raw * 10); 

    // 4. Компенсация падения напряжения на шунте
    // Используем ee_shunt_mom из EEPROM
    v_drop_mv = ((int32)i_bat_ma * ee_shunt_mom) / 1000;
    
    if (current_mode != MODE_LBP) {
        v_bat_mv -= v_drop_mv; // Реальное напряжение на химии АКБ
    }

    // 5. Интегрирование емкости (Ампер-секунды в мАч)
    ah_total_ma += (i_bat_ma / 3600);

    // Сброс для следующего цикла
    sum_u = 0;
    sum_i = 0;
    samples = 0;
    sys_flags.flag_data_ready = FALSE;
}

/**
 * СОХРАНЕНИЕ КАЛИБРОВКИ (Вызывается из меню настроек)
 */
void save_v_calib(int16 new_calib) {
    ee_v_calib = new_calib;
    write_eeprom(0x09, (int8)new_calib);
}