// Hardware interaction for the MPU-6050 and DHT11 sensors, RMS processing, 
// and per-sensor alert evaluation with cooldown logic

#include <Arduino.h>
#include <Wire.h>
#include <DHT.h>
#include "constants.h"
#include "types.h"

extern Telemetry  data;
extern Config     settings;
extern AlertState alerts;
extern DHT        dht;

// Reads X/Y/Z acceleration from the MPU-6050 over I2C 
// computes the Euclidean magnitude so vibration is orientation independent
void updateInertialData() {
    Wire.beginTransmission(MPU_ADDR);
    Wire.write(0x3B); 
    Wire.endTransmission(false);
    Wire.requestFrom(MPU_ADDR, 6, true);

    if (Wire.available() == 6) {
        int16_t ax = (Wire.read() << 8) | Wire.read();
        int16_t ay = (Wire.read() << 8) | Wire.read();
        int16_t az = (Wire.read() << 8) | Wire.read();

        // All-zero output showcases a disconnected or failed sensor
        data.mpuReady = (ax != 0 || ay != 0 || az != 0);

        // Convert raw LSB to G-force (16384 LSB/g) at the default ±2g range
        float gx = ax / 16384.0f;
        float gy = ay / 16384.0f;
        float gz = az / 16384.0f;
        data.magnitude = sqrtf(gx*gx + gy*gy + gz*gz);
    }
}

// Reads temperature and humidity from the DHT11
// Keeps the last valid reading on a failed sample because the DHT11 fails occasionally
// and returning NaN would cause the display to show unusable data
void updateClimateData() {
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) {
        data.tempC    = t;
        data.humidity = h;
        data.dhtReady = true;
    }
}

// Computes RMS vibration over a 1-second rolling window.
// RMS is used instead of a simple average because it weights larger deviations
// more heavily, making it more sensitive to machine impacts and anomalies
void processRMS(float val) {
    static float buffer[RMS_BUF_SIZE];
    static int   idx  = 0;
    static bool  full = false;

    buffer[idx] = val * val;
    idx = (idx + 1) % RMS_BUF_SIZE;
    if (idx == 0) full = true;

    float sum   = 0;
    int   count = full ? RMS_BUF_SIZE : idx;
    for (int i = 0; i < count; i++) sum += buffer[i];{
        data.rmsValue = sqrtf(sum / count);
    }
}

// Evaluates one sensor value against its thresholds
// Escalation requires the value to stay above the threshold for ALERT_COOLDOWN_MS
// Recovery is immediate — no cooldown needed to return to a better state
static void evaluateSensor(SensorAlert &alert, float delta,
                            float warnDelta, float alertDelta) {
    unsigned long now = millis();
    AlertLevel target;

    if      (delta >= alertDelta) {
        target = LEVEL_ALERT;
    } else if (delta >= warnDelta) {
        target = LEVEL_WARNING;
    } else {
        target = LEVEL_NORMAL;
    }

    if (target > alert.level) {
        if (!alert.pending) {
            alert.pending    = true;
            alert.exceededAt = now;
        } else if (now - alert.exceededAt >= ALERT_COOLDOWN_MS) {
            alert.level   = target;
            alert.pending = false;
        }
    } else {
        alert.level   = target;
        alert.pending = false;
    }
}

// Compares all sensor evaluations against their calibrated baselines
void evaluateAlerts() {
    evaluateSensor(alerts.vibration,
                   data.rmsValue - settings.baseVib,
                   settings.vibWarn,  settings.vibAlert);
    evaluateSensor(alerts.temperature,
                   data.tempC - settings.baseTemp,
                   settings.tempWarn, settings.tempAlert);
    evaluateSensor(alerts.humidity,
                   data.humidity - settings.baseHumidity,
                   settings.humWarn,  settings.humAlert);
}

// Returns the worst alert level across all three sensors
AlertLevel getWorstAlert() {
    AlertLevel worst = LEVEL_NORMAL;
    if (alerts.vibration.level   > worst) {
        worst = alerts.vibration.level;
    }
    if (alerts.temperature.level > worst) {
        worst = alerts.temperature.level;
    }
    if (alerts.humidity.level    > worst) {
        worst = alerts.humidity.level;
    }
    return worst;
}

// Overall health percentage which each sensor contributes equally
int getHealthPercent() {
    auto score = [](AlertLevel lvl) -> int {
        if (lvl == LEVEL_NORMAL){
            return 100;
        }
        if (lvl == LEVEL_WARNING) {
            return 60;
        }
        return 20;
    };
    return (score(alerts.vibration.level) +
            score(alerts.temperature.level) +
            score(alerts.humidity.level)) / 3;
}