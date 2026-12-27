#include "st7920display.hpp"
#include <stdexcept>
#include <chrono>
#include <thread>

St7920Display::St7920Display()
    : backlightOn_(false) {
    // Constructor - pin initialization simplified
    setCs(true);
    setClk(false);
    setData(false);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

St7920Display::~St7920Display() = default;

void St7920Display::setCs(bool state) {
    (void)state;
    // Real implementation would control GPIO11 (CS), active low
}

void St7920Display::setClk(bool state) {
    (void)state;
    // Real implementation would control GPIO9 (CLK)
}

void St7920Display::setData(bool state) {
    (void)state;
    // Real implementation would control GPIO10 (DATA)
}

void St7920Display::delayUs(uint32_t us) {
    std::this_thread::sleep_for(std::chrono::microseconds(us));
}

void St7920Display::spiWrite(uint8_t data) {
    for (int i = 7; i >= 0; --i) {
        setData((data >> i) & 1);
        setClk(true);
        delayUs(1);
        setClk(false);
        delayUs(1);
    }
}

void St7920Display::sendCommand(uint8_t cmd) {
    setCs(false);        // CS active (low)
    setData(false);      // Command mode
    spiWrite(cmd);
    setCs(true);         // CS inactive (high)
}

void St7920Display::sendData(uint8_t data) {
    setCs(false);        // CS active (low)
    setData(true);       // Data mode
    spiWrite(data);
    setCs(true);         // CS inactive (high)
}

void St7920Display::init() {
    // ST7920 initialization sequence
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    // Wake up sequence
    sendCommand(0x30);
    delayUs(10000);

    sendCommand(0x30);
    delayUs(100);

    sendCommand(0x30);
    delayUs(100);

    sendCommand(0x20);  // Set 4-bit mode
    delayUs(100);

    // Display off
    sendCommand(0x08);  // Display off, cursor off, blink off
    delayUs(100);

    // Clear display
    sendCommand(0x01);
    delayUs(2000);

    // Set display mode
    sendCommand(0x06);  // Entry mode: increment, no shift
    delayUs(100);

    // Display on
    sendCommand(0x0C);  // Display on
    delayUs(100);
}

void St7920Display::clear() {
    sendCommand(0x01);  // Clear display
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
}

void St7920Display::setCursor(uint8_t col, uint8_t row) {
    // ST7920 page addressing
    uint8_t addr = 0x80 | col;  // Set DDRAM address
    if (row > 0) {
        uint8_t page = row / 8;
        addr |= 0xB0 | page;  // Set page address
    }
    sendCommand(addr);
}

void St7920Display::writeChar(char c) {
    sendData(static_cast<uint8_t>(c));
}

void St7920Display::writeString(const std::string& str) {
    for (char c : str) {
        writeChar(c);
    }
}

void St7920Display::backlightOn() {
    backlightOn_ = true;
    // ST7920 modules may have separate backlight control
}

void St7920Display::backlightOff() {
    backlightOn_ = false;
}

void St7920Display::displayOn() {
    sendCommand(0x0C);  // Display on
}

void St7920Display::displayOff() {
    sendCommand(0x08);  // Display off
}