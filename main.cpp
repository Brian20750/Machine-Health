#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal.h>
#include <DHT.h>
#include <IRremote.hpp>
#include "constants.h"
#include "types.h"

DHT           dht(PIN_DHT, DHTTYPE);
LiquidCrystal lcd(PIN_LCD_RS, PIN_LCD_EN, PIN_LCD_D4, PIN_LCD_D5, PIN_LCD_D6, PIN_LCD_D7);
Telemetry     data;
Config        settings;
AlertState    alerts;
SystemState   currentState  = STATE_OFF;
DisplayScreen currentScreen = SCREEN_HEALTH;
bool          adjustMode    = false;

unsigned long lastSample    = 0;
unsigned long lastDisplay   = 0;
unsigned long lastDHT       = 0;
unsigned long lastBuzzer    = 0;  // controls the on/off beep interval
unsigned long lastBuzzerTog = 0;  // controls the buzzer click frequency
unsigned long calStartTime  = 0;
unsigned long bootTime      = 0;
bool          buzzerState   = false;

// Forward declarations
void updateInertialData();
void updateClimateData();
void processRMS(float val);
void evaluateAlerts();
AlertLevel getWorstAlert();
int  getHealthPercent();
void handleIR();
void updateDisplay();
void updateBuzzer();
void updateLEDs();
void runStartupCheck();

// Writes a C-string centered in a 16-char LCD row
void lcdCenter(const char* text) {
    int len     = strlen(text);
    int padding = (16 - len) / 2;
    if (padding < 0){
        padding = 0;
    }
    for (int i = 0; i < padding; i++) {
        lcd.print(' ');
    }
    lcd.print(text);
    int trail = 16 - padding - len;
    for (int i = 0; i < trail; i++){
        lcd.print(' ');
    }
}

// Formats a labeled float into a fixed buffer and prints it centered
void lcdCenterFloat(const char* prefix, float val, uint8_t decimals, const char* suffix) {
    char num[8];
    char buf[17];
    dtostrf(val, 1, decimals, num);
    snprintf(buf, sizeof(buf), "%s%s%s", prefix, num, suffix);
    lcdCenter(buf);
}

float toF(float c) { 
    return c * 9.0f / 5.0f + 32.0f; 
}

const char* condStr(AlertLevel lvl) {
    if (lvl == LEVEL_ALERT){
        return "ALERT";
    }
    if (lvl == LEVEL_WARNING) {
        return "WARNING";
    }
    return "NORMAL";
}

void setup() {
    Serial.begin(115200);
    Wire.begin();
    dht.begin();
    lcd.begin(16, 2);

    pinMode(PIN_BUZZER, OUTPUT);
    pinMode(PIN_LED_R,  OUTPUT);
    pinMode(PIN_LED_G,  OUTPUT);
    pinMode(PIN_LED_B,  OUTPUT);
    digitalWrite(PIN_BUZZER, LOW);
    analogWrite(PIN_LCD_CONTRAST, 125);

    IrReceiver.begin(PIN_IR_RECV, ENABLE_LED_FEEDBACK);

    bootTime = millis();
    runStartupCheck();
    Serial.println(F("BOOT_COMPLETE"));
}

void loop() {
    unsigned long now = millis();

    handleIR();

    if (currentState == STATE_OFF) {
        static unsigned long lastOffDraw = 0;
        if (now - lastOffDraw >= 500) {
            lastOffDraw = now;
            lcd.setCursor(0, 0); lcdCenter("POWERED  OFF");
            lcd.setCursor(0, 1); lcdCenter("PWR to Start");
        }
        digitalWrite(PIN_BUZZER, LOW);
        digitalWrite(PIN_LED_R, LOW);
        digitalWrite(PIN_LED_G, LOW);
        digitalWrite(PIN_LED_B, LOW);
        return;
    }

    // Accelerometer — 50 Hz
    if (now - lastSample >= SAMPLE_RATE_MS) {
        lastSample = now;
        updateInertialData();

        if (currentState == STATE_CALIBRATING || currentState == STATE_READING) {
            processRMS(data.magnitude);
        }

        if (currentState == STATE_READING && settings.isCalibrated) {
            evaluateAlerts();
            Serial.print(now);                              Serial.print(',');
            Serial.print((int)(data.rmsValue * 1000));      Serial.print(',');
            Serial.print((int)(settings.baseVib * 1000));   Serial.print(',');
            Serial.print(data.tempC,  1);                   Serial.print(',');
            Serial.print(settings.baseTemp, 1);             Serial.print(',');
            Serial.print(data.humidity, 1);                 Serial.print(',');
            Serial.print(settings.baseHumidity, 1);         Serial.print(',');
            Serial.println((now - bootTime) / 1000);
        }
    }

    // DHT — 1 Hz
    if (now - lastDHT >= DHT_RATE_MS) {
        lastDHT = now;
        updateClimateData();
    }

    // Display + LEDs — 4 Hz
    if (now - lastDisplay >= DISPLAY_RATE_MS) {
        lastDisplay = now;
        updateDisplay();
        updateLEDs();
    }

    // Buzzer — checked every loop, non-blocking
    updateBuzzer();

    // Calibration complete
    if (currentState == STATE_CALIBRATING) {
        if (now - calStartTime >= CAL_DURATION_MS) {
            settings.baseVib      = data.rmsValue;
            settings.baseTemp     = data.tempC;
            settings.baseHumidity = data.humidity;
            settings.isCalibrated = true;
            currentState          = STATE_READING;
            adjustMode            = false;
            lcd.clear();
            Serial.println(F("CALIBRATION_SUCCESS"));
        }
    }
}

// Checks if sensors respond on boot
void runStartupCheck() {
    lcd.clear();
    lcd.setCursor(0, 0); lcdCenter("HEALTH MONITOR");
    lcd.setCursor(0, 1); lcdCenter("Checking...");
    delay(2000);

    // Test DHT
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    data.dhtReady = (!isnan(t) && !isnan(h));
    if (data.dhtReady){
        data.tempC = t; data.humidity = h; 
    }

    // Test MPU via I2C
    Wire.beginTransmission(MPU_ADDR);
    Wire.write(0x3B);
    Wire.endTransmission(false);
    Wire.requestFrom(MPU_ADDR, 6, true);
    if (Wire.available() == 6) {
        int16_t ax = (Wire.read() << 8) | Wire.read();
        int16_t ay = (Wire.read() << 8) | Wire.read();
        int16_t az = (Wire.read() << 8) | Wire.read();
        data.mpuReady = (ax != 0 || ay != 0 || az != 0);
    }

    lcd.clear();
    lcd.setCursor(0, 0);
    if (data.mpuReady && data.dhtReady) {
        lcdCenter("Sensors  OK");
        lcd.setCursor(0, 1);
        lcdCenter("PWR to Start");
    } else {
        lcdCenter("Sensor  FAIL");
        lcd.setCursor(0, 1);
        char failed[17] = "";
        if (!data.mpuReady) strncat(failed, "MPU ", sizeof(failed) - strlen(failed) - 1);
        if (!data.dhtReady) strncat(failed, "DHT",  sizeof(failed) - strlen(failed) - 1);
        lcdCenter(failed);
    }
    delay(2500);
    lcd.clear();
}

void updateDisplay() {
    char buf[17];

    if (currentState == STATE_ON) {
        lcd.setCursor(0, 0); lcdCenter("MACHINE MONITOR");
        lcd.setCursor(0, 1); lcdCenter("CAL to Calibrate");
        return;
    }

    if (currentState == STATE_CALIBRATING) {
        lcd.setCursor(0, 0); lcdCenter("Please  Wait");
        lcd.setCursor(0, 1); lcdCenter("Calibrating...");
        return;
    }

    switch (currentScreen) {

        case SCREEN_HEALTH: {
            int h = getHealthPercent();
            snprintf(buf, sizeof(buf), "Health: %d%%", h);
            lcd.setCursor(0, 0); lcdCenter(buf);
            snprintf(buf, sizeof(buf), "Cond: %s", condStr(getWorstAlert()));
            lcd.setCursor(0, 1); lcdCenter(buf);
            break;
        }

        case SCREEN_VIBRATION:
            lcd.setCursor(0, 0);
            if (adjustMode) {
                lcdCenter("Tolerance");
                lcd.setCursor(0, 1);
                lcdCenterFloat("+/- ", settings.vibWarn, 2, "g");
            } else {
                lcdCenterFloat("VIB  ", data.rmsValue,    2, "g");
                lcd.setCursor(0, 1);
                lcdCenterFloat("BASE ", settings.baseVib, 2, "g");
            }
            break;

        case SCREEN_TEMPERATURE:
            lcd.setCursor(0, 0);
            if (adjustMode) {
                lcdCenter("Tolerance");
                lcd.setCursor(0, 1);
                lcdCenterFloat("+/- ", settings.tempWarn, 1, "F");
            } else {
                lcdCenterFloat("TEMP  ", toF(data.tempC),        1, "F");
                lcd.setCursor(0, 1);
                lcdCenterFloat("BASE  ", toF(settings.baseTemp), 1, "F");
            }
            break;

        case SCREEN_HUMIDITY:
            lcd.setCursor(0, 0);
            if (adjustMode) {
                lcdCenter("Tolerance");
                lcd.setCursor(0, 1);
                lcdCenterFloat("+/- ", settings.humWarn, 1, "%");
            } else {
                lcdCenterFloat("HUM   ", data.humidity,          1, "%");
                lcd.setCursor(0, 1);
                lcdCenterFloat("BASE  ", settings.baseHumidity,  1, "%");
            }
            break;
    }
}

void updateLEDs() {
    if (currentState == STATE_OFF) {
        digitalWrite(PIN_LED_R, LOW);
        digitalWrite(PIN_LED_G, LOW);
        digitalWrite(PIN_LED_B, LOW);
        return;
    }
    if (currentState == STATE_ON) {
        analogWrite(PIN_LED_R, 255);
        analogWrite(PIN_LED_G, 255);
        analogWrite(PIN_LED_B, 255);
        return;
    }
    if (currentState == STATE_CALIBRATING) {
        analogWrite(PIN_LED_R, 255);
        analogWrite(PIN_LED_G, LOW);
        digitalWrite(PIN_LED_B, 225);
        return;
    }
    if (adjustMode) {
        analogWrite(PIN_LED_R, 255);
        digitalWrite(PIN_LED_G, LOW);
        analogWrite(PIN_LED_B, 180);
        return;
    }
    AlertLevel worst = getWorstAlert();
    switch (worst) {
        case LEVEL_NORMAL:
            digitalWrite(PIN_LED_R, LOW);
            digitalWrite(PIN_LED_G, HIGH);
            digitalWrite(PIN_LED_B, LOW);
            break;
        case LEVEL_WARNING:
            analogWrite(PIN_LED_R, 255);
            analogWrite(PIN_LED_G, 80);
            digitalWrite(PIN_LED_B, LOW);
            break;
        case LEVEL_ALERT:
            analogWrite(PIN_LED_R, 255);
            digitalWrite(PIN_LED_G, LOW);
            digitalWrite(PIN_LED_B, LOW);
            break;
    }
}

// Drives the buzzer with digitalWrite instead of tone() to avoid the Timer2
// conflict between the IRremote library and the Arduino tone() function.
void updateBuzzer() {
    if (currentState != STATE_READING) {
        digitalWrite(PIN_BUZZER, LOW);
        buzzerState = false;
        return;
    }

    AlertLevel worst = getWorstAlert();
    if (worst == LEVEL_NORMAL) {
        digitalWrite(PIN_BUZZER, LOW);
        buzzerState = false;
        return;
    }

    unsigned long now     = millis();
    // Beep interval
    unsigned long beepInterval = (worst == LEVEL_ALERT) ? 300UL : 800UL;
    // Click frequency 
    unsigned long clickInterval = 1; // 1ms toggle = ~500Hz tone

    // Toggle the beep rate
    if (now - lastBuzzer >= beepInterval) {
        lastBuzzer  = now;
        buzzerState = !buzzerState;
        if (!buzzerState) digitalWrite(PIN_BUZZER, LOW);
    }

    // While the beep is active, rapidly toggle to produce sound
    if (buzzerState && now - lastBuzzerTog >= clickInterval) {
        lastBuzzerTog = now;
        digitalWrite(PIN_BUZZER, !digitalRead(PIN_BUZZER));
    }
}

void handleIR() {
    if (!IrReceiver.decode()) return;

    uint32_t cmd = IrReceiver.decodedIRData.decodedRawData;
    if (cmd == 0) { IrReceiver.resume(); return; }

    switch (cmd) {

        case CMD_POWER:
            currentState = (currentState == STATE_OFF) ? STATE_ON : STATE_OFF;
            adjustMode   = false;
            digitalWrite(PIN_BUZZER, LOW);
            buzzerState  = false;
            lcd.clear();
            break;

        case CMD_CAL:
            if (currentState != STATE_OFF) {
                currentState = STATE_CALIBRATING;
                calStartTime = millis();
                adjustMode   = false;
                digitalWrite(PIN_BUZZER, LOW);
                buzzerState  = false;
                lcd.clear();
            }
            break;

        case CMD_LEFT:
            if (currentState != STATE_READING) break;
            if (adjustMode) {
                switch (currentScreen) {
                    case SCREEN_VIBRATION:
                        settings.vibWarn  = max(VIB_WARN_MIN,  settings.vibWarn  - VIB_TOL_STEP);
                        settings.vibAlert = max(VIB_WARN_MIN,  settings.vibAlert - VIB_TOL_STEP);
                        break;
                    case SCREEN_TEMPERATURE:
                        settings.tempWarn  = max(TEMP_WARN_MIN, settings.tempWarn  - TEMP_TOL_STEP);
                        settings.tempAlert = max(TEMP_WARN_MIN, settings.tempAlert - TEMP_TOL_STEP);
                        break;
                    case SCREEN_HUMIDITY:
                        settings.humWarn  = max(HUM_WARN_MIN,  settings.humWarn  - HUM_TOL_STEP);
                        settings.humAlert = max(HUM_WARN_MIN,  settings.humAlert - HUM_TOL_STEP);
                        break;
                    default: break;
                }
            } else {
                currentScreen = (DisplayScreen)((currentScreen + 3) % 4);
                lcd.clear();
            }
            break;

        case CMD_RIGHT:
            if (currentState != STATE_READING){
                break;
            }
            if (adjustMode) {
                switch (currentScreen) {
                    case SCREEN_VIBRATION:
                        settings.vibWarn  += VIB_TOL_STEP;
                        settings.vibAlert += VIB_TOL_STEP;
                        break;
                    case SCREEN_TEMPERATURE:
                        settings.tempWarn  += TEMP_TOL_STEP;
                        settings.tempAlert += TEMP_TOL_STEP;
                        break;
                    case SCREEN_HUMIDITY:
                        settings.humWarn  += HUM_TOL_STEP;
                        settings.humAlert += HUM_TOL_STEP;
                        break;
                    default: break;
                }
            } else {
                currentScreen = (DisplayScreen)((currentScreen + 1) % 4);
                lcd.clear();
            }
            break;

        case CMD_SELECT:
            if (currentState == STATE_READING && currentScreen != SCREEN_HEALTH) {
                adjustMode = !adjustMode;
                lcd.clear();
            }
            break;

        case CMD_RESET:
            alerts.vibration   = SensorAlert();
            alerts.temperature = SensorAlert();
            alerts.humidity    = SensorAlert();
            adjustMode         = false;
            currentScreen      = SCREEN_HEALTH;
            digitalWrite(PIN_BUZZER, LOW);
            buzzerState        = false;
            lcd.clear();
            Serial.println(F("ALERTS_RESET"));
            break;
    }

    IrReceiver.resume();
}