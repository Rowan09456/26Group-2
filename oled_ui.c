#include "oled_ui.h"
#include "ssd1306_i2c.h"
#include <stdio.h>
#include <string.h>

static const char* State_Text(SystemState s) {
    switch (s) {
        case STATE_NORMAL:   return "NORMAL";
        case STATE_ALARM:    return "ALARM";
        case STATE_ESTOP:    return "E-STOP";
        case STATE_RECOVERY: return "RECOVERY";
        default:             return "UNKNOWN";
    }
}

void OledUI_Init(void) {
    SSD1306_initialise();
}

void OledUI_ShowRTC(const char *timestamp) {
    char dateLine[24];
    char timeLine[24];

    ClearDisplay();
    WriteString(0, 0, (uint8_t *)"SYSTEM RTC");

    if (strlen(timestamp) >= 19) {
        snprintf(dateLine, sizeof(dateLine), "DATE: %.10s", timestamp);
        snprintf(timeLine, sizeof(timeLine), "TIME: %s", timestamp + 11);
        WriteString(0, 20, (uint8_t *)dateLine);
        WriteString(0, 36, (uint8_t *)timeLine);
    } else {
        WriteString(0, 24, (uint8_t *)timestamp);
    }

    WriteString(0, 52, (uint8_t *)"[BTN -> MOTORS]");
    UpdateDisplay();
}

// Page 1: Status, Current, RPM, Temperature & Total Vibration
void OledUI_ShowMotorPage1(const Motor *m) {
    char text[28];
    const char *stateStr = State_Text(m->state);

    ClearDisplay();

    snprintf(text, sizeof(text), "M%d [1/2]: %s", m->motorNumber, stateStr);
    WriteString(0, 0, (uint8_t *)text);

    snprintf(text, sizeof(text), "I:%.1f/%.1fA %d%s", m->currentA, m->currentB, m->rpm, m->direction);
    WriteString(0, 16, (uint8_t *)text);

    snprintf(text, sizeof(text), "T:%.1fC V:%.3fg", m->temperature, m->vibration);
    WriteString(0, 32, (uint8_t *)text);

    snprintf(text, sizeof(text), "%s", (m->state == STATE_NORMAL) ? "ALL CHECKS OK" : m->faultReason);
    WriteString(0, 48, (uint8_t *)text);

    UpdateDisplay();
}

// Page 2: X, Y, Z Axis Vibration Breakdown + Frequency/Phase
void OledUI_ShowMotorPage2(const Motor *m) {
    char text[28];

    ClearDisplay();

    snprintf(text, sizeof(text), "M%d [2/2] VIB XYZ", m->motorNumber);
    WriteString(0, 0, (uint8_t *)text);

    snprintf(text, sizeof(text), "X:%.3fg  Y:%.3fg", m->vibX, m->vibY);
    WriteString(0, 18, (uint8_t *)text);

    snprintf(text, sizeof(text), "Z:%.3fg TOT:%.3fg", m->vibZ, m->vibration);
    WriteString(0, 34, (uint8_t *)text);

    snprintf(text, sizeof(text), "%.1fHz %.1fdeg", m->frequency, m->phaseAngle);
    WriteString(0, 50, (uint8_t *)text);

    UpdateDisplay();
}