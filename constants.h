// Hardware pin assignments, sensor configuration, alert thresholds, and timing constants

#ifndef CONSTANTS_H
#define CONSTANTS_H
#include <Arduino.h>

// Pin assignments & PWM-capable pins (3, 5, 6)
#define PIN_BUZZER        2
#define PIN_LED_R         3
#define PIN_LED_G         4
#define PIN_LED_B         5
#define PIN_LCD_CONTRAST  6
#define PIN_LCD_EN        7
#define PIN_LCD_D4        8
#define PIN_LCD_D5        9
#define PIN_LCD_D6        10
#define PIN_LCD_D7        11
#define PIN_IR_RECV       12
#define PIN_LCD_RS        A2
#define PIN_DHT           A3

// Sensor configuration
#define MPU_ADDR          0x68
#define DHTTYPE           DHT11
#define RMS_BUF_SIZE      50
#define CAL_DURATION_MS   5000UL
#define SMOOTH_ALPHA      0.2f

// Default alert thresholds
#define VIB_WARN_DEFAULT   0.30f
#define VIB_ALERT_DEFAULT  0.60f
#define TEMP_WARN_DEFAULT  5.0f
#define TEMP_ALERT_DEFAULT 10.0f
#define HUM_WARN_DEFAULT   15.0f
#define HUM_ALERT_DEFAULT  25.0f

// Tolerance step sizes per button press
#define VIB_TOL_STEP       0.05f
#define TEMP_TOL_STEP      0.5f
#define HUM_TOL_STEP       0.5f

// Minimum allowable warning threshold
#define VIB_WARN_MIN       0.05f
#define TEMP_WARN_MIN      0.5f
#define HUM_WARN_MIN       0.5f

// Sensor must exceed threshold for this long before alert fires
#define ALERT_COOLDOWN_MS  1500UL

// Task scheduling intervals
#define SAMPLE_RATE_MS     20
#define DISPLAY_RATE_MS    250
#define DHT_RATE_MS        1000UL

// IR remote command codes
enum IR_Codes {
    CMD_POWER  = 0xBA45FF00,
    CMD_CAL    = 0xB847FF00,
    CMD_SELECT = 0xBF40FF00,  // Enter/exit tolerance adjust mode
    CMD_LEFT   = 0xBB44FF00,  // Navigate left or decrease tolerance
    CMD_RIGHT  = 0xBC43FF00,  // Navigate right or increase tolerance
    CMD_RESET  = 0xF30CFF00   // Clear all active alerts
};

#endif