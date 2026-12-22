// NOMAD wiring. Numbers are ESP32-P4 GPIOs; P1 is the 40-pin header on the back of the Waveshare screen board.
#pragma once
constexpr int GPS_RX = 30;     // P1-22  <- GPS TX
constexpr int GPS_TX = 29;     // P1-20  -> GPS RX
constexpr int MESH_RX = 32;    // P1-31  <- Heltec TX (GPIO43), through 4.7k
constexpr int MESH_TX = 28;    // P1-16  -> Heltec RX (GPIO44). Let go while the radio is off
constexpr int BTN_ACTION = 35; // the board's own BOOT button, to ground. Holding it while switching on starts the loader instead of NOMAD
constexpr int BAT_ADC = 20;    // on the board: battery through 200k/100k, so the pin sees a third of the voltage
constexpr float BAT_SCALE = 3.0f;
// Compass (LSM303AGR): P1-4 SDA, P1-6 SCL, shared with touch. Power for it and the GPS is 3.3 V (P1-2, P1-18), which goes off with the phone.
// On the board already: touch I2C 7/8, SD 39-44, Wi-Fi SDIO 14-19 + reset 54. The audio amplifier (enable 53) is held off: NOMAD has no speaker
constexpr int I2C_SDA_PIN = 7, I2C_SCL_PIN = 8, AMP_EN = 53;
