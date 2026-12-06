#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

#include "motor_types.h"
#include "current_sensor.h"
#include "power_calc.h"
#include "temp_vibration.h"
#include "rpm_direction.h"
#include "oled_ui.h"
#include "ds3231_rtc.h"

// ==========================================
// I2C Configuration
// ==========================================
#define I2C_PORT        i2c1
#define I2C_SDA_PIN     6
#define I2C_SCL_PIN     7

#define RTC_I2C_PORT    i2c0
#define RTC_SDA_PIN     0
#define RTC_SCL_PIN     1

// ==========================================
// Button Configuration (Active-LOW to GND)
// ==========================================
#define SCREEN_BTN_PIN  14  // Cycle OLED screens (0..10)
#define ESTOP_BTN_PIN   15  // Toggle Emergency Stop
#define ALARM_BTN_PIN   13  // Acknowledge / Reset Latched Alarms

// ==========================================
// Fault Thresholds
// ==========================================
#define TEMP_THRESHOLD      75.0f
#define VIBRATION_THRESHOLD 0.500f
#define CURRENT_THRESHOLD   15.0f
#define MIN_RUNNING_CURRENT 1.0f

// ==========================================
// Five Simulated Motors
// ==========================================
Motor motors[5] = {
    {.motorNumber = 1, .state = STATE_NORMAL, .faultReason = "NONE"},
    {.motorNumber = 2, .state = STATE_NORMAL, .faultReason = "NONE"},
    {.motorNumber = 3, .state = STATE_NORMAL, .faultReason = "NONE"},
    {.motorNumber = 4, .state = STATE_NORMAL, .faultReason = "NONE"},
    {.motorNumber = 5, .state = STATE_NORMAL, .faultReason = "NONE"}
};

bool globalEStop = false;
bool alarmLatched[5] = {false, false, false, false, false};
bool faultCleared[5] = {false, false, false, false, false};
int recoveryTicks[5] = {0, 0, 0, 0, 0};

int currentScreen = 0; // 0 = RTC Screen, 1..10 = Motors 1..5 (Page 1 & Page 2 each)

volatile bool screenBtnPressed = false;
volatile bool estopBtnPressed  = false;
volatile bool alarmBtnPressed  = false;

// ==========================================
// Timestamped Fault Event Log
// ==========================================
#define MAX_LOGS 10
typedef struct {
    char timestamp[24];
    int motorNum;
    char event[32];
} FaultLog;

FaultLog faultLogs[MAX_LOGS];
int logCount = 0;

void Add_Fault_Log(int motorNum, const char *eventMsg) {
    if (logCount > 0 && faultLogs[0].motorNum == motorNum && strcmp(faultLogs[0].event, eventMsg) == 0) {
        return;
    }

    for (int i = MAX_LOGS - 1; i > 0; i--) {
        faultLogs[i] = faultLogs[i - 1];
    }

    DS3231_GetTimestamp(RTC_I2C_PORT, faultLogs[0].timestamp, sizeof(faultLogs[0].timestamp));
    faultLogs[0].motorNum = motorNum;
    snprintf(faultLogs[0].event, sizeof(faultLogs[0].event), "%s", eventMsg);

    if (logCount < MAX_LOGS) logCount++;

    printf("[EVENT LOG] %s | M%d: %s\n",
           faultLogs[0].timestamp, motorNum, eventMsg);
}

// ==========================================
// Multi-Button GPIO Interrupt & Debounce
// ==========================================
void Button_Callback(uint gpio, uint32_t events) {
    if (events & GPIO_IRQ_EDGE_FALL) {
        if (gpio == SCREEN_BTN_PIN) {
            screenBtnPressed = true;
        } else if (gpio == ESTOP_BTN_PIN) {
            estopBtnPressed = true;
        } else if (gpio == ALARM_BTN_PIN) {
            alarmBtnPressed = true;
        }
    }
}

void Setup_Single_Button(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
    gpio_set_irq_enabled(pin, GPIO_IRQ_EDGE_FALL, true);
}

void Buttons_Init(void) {
    gpio_init(SCREEN_BTN_PIN);
    gpio_set_dir(SCREEN_BTN_PIN, GPIO_IN);
    gpio_pull_up(SCREEN_BTN_PIN);
    gpio_set_irq_enabled_with_callback(
        SCREEN_BTN_PIN,
        GPIO_IRQ_EDGE_FALL,
        true,
        &Button_Callback
    );

    Setup_Single_Button(ESTOP_BTN_PIN);
    Setup_Single_Button(ALARM_BTN_PIN);
}

void Check_Buttons(void) {
    // 1. Screen Navigation Button (GP14)
    if (screenBtnPressed) {
        screenBtnPressed = false;
        sleep_ms(30);
        if (!gpio_get(SCREEN_BTN_PIN)) {
            currentScreen = (currentScreen + 1) % 11;

            // Once you finish cycling through all screens and return to Motor 1,
            // restart all motors in their original fault profiles
            if (currentScreen == 1) {
                for (int i = 0; i < 5; i++) {
                    faultCleared[i] = false;
                }
                printf("\n>>> Returned to Motor 1: All motor fault profiles re-armed <<<\n");
            }

            if (currentScreen == 0) {
                printf("\n>>> Switched to RTC Screen <<<\n");
            } else {
                int motorIdx = (currentScreen - 1) / 2;
                int pageNum  = ((currentScreen - 1) % 2) + 1;
                printf("\n>>> Switched to Motor %d (Page %d/2) <<<\n", motorIdx + 1, pageNum);
            }

            while (!gpio_get(SCREEN_BTN_PIN)) sleep_ms(10);
            sleep_ms(30);
        }
    }

    // 2. Emergency Stop Button (GP15)
    if (estopBtnPressed) {
        estopBtnPressed = false;
        sleep_ms(30);
        if (!gpio_get(ESTOP_BTN_PIN)) {
            globalEStop = !globalEStop;

            if (globalEStop) {
                printf("\n!!! EMERGENCY STOP ACTIVATED !!!\n");
                Add_Fault_Log(0, "E-STOP ACTIVATED");
            } else {
                printf("\n>>> EMERGENCY STOP RELEASED <<<\n");
                Add_Fault_Log(0, "E-STOP RELEASED");
                for (int i = 0; i < 5; i++) {
                    recoveryTicks[i] = 10; // ~1 second recovery state
                }
            }

            while (!gpio_get(ESTOP_BTN_PIN)) sleep_ms(10);
            sleep_ms(30);
        }
    }

    // 3. Alarm Acknowledge / Reset Button (GP13)
    if (alarmBtnPressed) {
        alarmBtnPressed = false;
        sleep_ms(30);
        if (!gpio_get(ALARM_BTN_PIN)) {
            printf("\n>>> ALARM RESET / ACKNOWLEDGE PRESSED <<<\n");
            Add_Fault_Log(0, "ALARM RESET");

            if (globalEStop) {
                globalEStop = false;
            }

            int activeMotorIdx = (currentScreen == 0) ? -1 : (currentScreen - 1) / 2;

            if (activeMotorIdx != -1) {
                alarmLatched[activeMotorIdx] = false;
                faultCleared[activeMotorIdx] = true;
                recoveryTicks[activeMotorIdx] = 10;
            } else {
                for (int i = 0; i < 5; i++) {
                    alarmLatched[i] = false;
                    faultCleared[i] = true;
                    recoveryTicks[i] = 10;
                }
            }

            while (!gpio_get(ALARM_BTN_PIN)) sleep_ms(10);
            sleep_ms(30);
        }
    }
}

// ==========================================
// Override Numbers to Healthy Baseline When Cleared
// ==========================================
void Normalize_Cleared_Motor(Motor *m) {
    int idx = m->motorNumber - 1;
    if (!faultCleared[idx] || globalEStop) return;

    if (m->temperature > TEMP_THRESHOLD) {
        m->temperature = 35.2f + (m->motorNumber * 0.4f);
    }

    if (m->vibration > VIBRATION_THRESHOLD) {
        m->vibX = 0.012f;
        m->vibY = 0.010f;
        m->vibZ = 0.014f;
        m->vibration = 0.021f;
    }

    if (m->currentA > CURRENT_THRESHOLD || m->currentA < MIN_RUNNING_CURRENT) {
        m->currentA = 5.2f;
    }
    if (m->currentB > CURRENT_THRESHOLD || m->currentB < MIN_RUNNING_CURRENT) {
        m->currentB = 5.1f;
    }

    if (m->rpm == 0) {
        m->rpm = 1750;
        m->direction = "FWD";
    }
    PowerCalc_Update(m, false);
}

// ==========================================
// Fault Evaluation & Latching State Machine
// ==========================================
void Evaluate_Faults(Motor *m, bool sensorOk) {
    int idx = m->motorNumber - 1;

    // Priority 1: Global Emergency Stop
    if (globalEStop) {
        m->state = STATE_ESTOP;
        m->faultReason = "E-STOP ACTIVE";
        return;
    }

    // Priority 2: Check Live Fault Conditions
    bool faultDetected = false;
    const char *reason = "NONE";

    if (!sensorOk && m->motorNumber == 1) {
        faultDetected = true;
        reason = "SENSOR ERROR";
    } else if (m->currentA > CURRENT_THRESHOLD || m->currentB > CURRENT_THRESHOLD) {
        faultDetected = true;
        reason = "OVERCURRENT";
    } else if ((m->currentA > MIN_RUNNING_CURRENT || m->currentB > MIN_RUNNING_CURRENT) && m->rpm == 0) {
        faultDetected = true;
        reason = "STALLED MOTOR";
    } else if (m->temperature > TEMP_THRESHOLD) {
        faultDetected = true;
        reason = "OVERHEATING";
    } else if (m->vibration > VIBRATION_THRESHOLD) {
        faultDetected = true;
        reason = "HIGH VIBRATION";
    }

    // Priority 3: Latch Alarm Until Reset Button (GP13) Is Pressed
    if (faultDetected && !faultCleared[idx]) {
        if (!alarmLatched[idx]) {
            Add_Fault_Log(m->motorNumber, reason);
        }
        alarmLatched[idx] = true;
        recoveryTicks[idx] = 0;
        m->state = STATE_ALARM;
        m->faultReason = reason;
    } else if (alarmLatched[idx]) {
        m->state = STATE_ALARM;
    } else if (recoveryTicks[idx] > 0) {
        recoveryTicks[idx]--;
        m->state = STATE_RECOVERY;
        m->faultReason = "RECOVERING";
    } else {
        m->state = STATE_NORMAL;
        m->faultReason = "NONE";
    }
}

// ==========================================
// Main Program
// ==========================================
int main() {
    stdio_init_all();
    sleep_ms(1500);

    // 1. Initialize i2c1 for OLED + GY-521
    i2c_init(I2C_PORT, 400 * 1000);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_PIN);
    gpio_pull_up(I2C_SCL_PIN);

    // 2. Initialize i2c0 for DS3231 RTC
    i2c_init(RTC_I2C_PORT, 400 * 1000);
    gpio_set_function(RTC_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(RTC_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(RTC_SDA_PIN);
    gpio_pull_up(RTC_SCL_PIN);

    // 3. Initialize Peripherals & All 3 Buttons
    Buttons_Init();
    OledUI_Init();

    bool mpuOk = TempVib_Init(I2C_PORT);
    if (!mpuOk) {
        printf("GY-521 (MPU6050) init failed!\n");
    }

    bool rtcOk = DS3231_Init(RTC_I2C_PORT);
    if (!rtcOk) {
        printf("DS3231 RTC not detected on GP0/GP1!\n");
    }



    printf("MOTOR MONITOR SYSTEM STARTED\n");
    printf("Buttons: GP14=Screen | GP15=E-Stop | GP13=Alarm Reset\n");

    float dx = 0.0f, dy = 0.0f, dz = 0.0f, mag = 0.0f;
    char timestamp[24];

    // 4. Main Loop
    while (1) {
        Check_Buttons();

        DS3231_GetTimestamp(RTC_I2C_PORT, timestamp, sizeof(timestamp));

        bool readOk = mpuOk && TempVib_ReadPhysicalXYZ(I2C_PORT, &dx, &dy, &dz, &mag);

        for (int i = 0; i < 5; i++) {
            CurrentSensor_Update(&motors[i], globalEStop);
            RpmDirection_Update(&motors[i], globalEStop);
            PowerCalc_Update(&motors[i], globalEStop);
            TempVib_UpdateMotor(&motors[i], dx, dy, dz, mag, readOk);
            Normalize_Cleared_Motor(&motors[i]);
            Evaluate_Faults(&motors[i], readOk);
        }

        if (currentScreen == 0) {
            printf("[%s] SYSTEM RTC SCREEN %s\n", timestamp, globalEStop ? "[E-STOP ACTIVE]" : "");
            OledUI_ShowRTC(timestamp);
        } else {
            int motorIdx = (currentScreen - 1) / 2;
            int pageNum  = ((currentScreen - 1) % 2) + 1;
            Motor *cur   = &motors[motorIdx];

            printf("[%s] M%d [P%d] | Ia:%.1fA Ib:%.1fA | %.1fC | XYZ:(%.3f,%.3f,%.3f) Tot:%.3fg | %dRPM %s | %s\n",
                   timestamp,
                   cur->motorNumber, pageNum,
                   cur->currentA, cur->currentB,
                   cur->temperature,
                   cur->vibX, cur->vibY, cur->vibZ, cur->vibration,
                   cur->rpm, cur->direction,
                   cur->faultReason);

            if (pageNum == 1) {
                OledUI_ShowMotorPage1(cur);
            } else {
                OledUI_ShowMotorPage2(cur);
            }
        }

        sleep_ms(100);
    }

    return 0;
}