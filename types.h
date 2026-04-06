// Shared data structures and state definitions used across the project

#ifndef TYPES_H
#define TYPES_H

#include <Arduino.h>

// System state machine
//   OFF --> ON              (power button)
//   ON  --> CALIBRATING     (calibration button)
//   CALIBRATING --> READING (automatic after CAL_DURATION_MS)
enum SystemState {
    STATE_OFF,
    STATE_ON,
    STATE_CALIBRATING,
    STATE_READING
};

// Per-sensor alert level
enum AlertLevel {
    LEVEL_NORMAL  = 0,
    LEVEL_WARNING = 1,
    LEVEL_ALERT   = 2
};

// Display pages 
enum DisplayScreen {
    SCREEN_HEALTH      = 0,
    SCREEN_VIBRATION   = 1,
    SCREEN_TEMPERATURE = 2,
    SCREEN_HUMIDITY    = 3
};

// Live sensor readings which are updated every cycle
struct Telemetry {
    float magnitude  = 0;
    float rmsValue   = 0;
    bool  mpuReady   = false;
    float tempC      = 25.0f;
    float humidity   = 50.0f;
    bool  dhtReady   = false;
};

// Calibration baselines and adjustable thresholds
struct Config {
    float baseVib      = 1.0f;
    float baseTemp     = 25.0f;
    float baseHumidity = 50.0f;
    bool  isCalibrated = false;

    // Warning and alert thresholds
    float vibWarn      = 0.30f;
    float vibAlert     = 0.60f;
    float tempWarn     = 5.0f;
    float tempAlert    = 10.0f;
    float humWarn      = 15.0f;
    float humAlert     = 25.0f;
};

struct SensorAlert {
    AlertLevel    level      = LEVEL_NORMAL;
    unsigned long exceededAt = 0;
    bool          pending    = false;
};

// All three sensor alerts together
struct AlertState {
    SensorAlert vibration;
    SensorAlert temperature;
    SensorAlert humidity;
};

#endif