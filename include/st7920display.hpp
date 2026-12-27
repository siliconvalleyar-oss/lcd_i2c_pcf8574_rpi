#ifndef ST7920DISPLAY_HPP
#define ST7920DISPLAY_HPP

#include "display.hpp"
#include <cstdint>

class St7920Display : public Display {
public:
    static constexpr uint8_t GPIO_CS = 11;
    static constexpr uint8_t GPIO_CLK = 9;
    static constexpr uint8_t GPIO_DATA = 10;

    St7920Display();
    virtual ~St7920Display();

    void init() override;
    void clear() override;
    void setCursor(uint8_t col, uint8_t row) override;
    void writeChar(char c) override;
    void writeString(const std::string& str) override;
    void backlightOn() override;
    void backlightOff() override;
    void displayOn() override;
    void displayOff() override;
    int getWidth() const override { return 128; }
    int getHeight() const override { return 64; }
    std::string getModel() const override { return "ST7920-128x64"; }

private:
    void sendCommand(uint8_t cmd);
    void sendData(uint8_t data);
    void spiWrite(uint8_t data);
    void setCs(bool state);
    void setClk(bool state);
    void setData(bool state);
    void delayUs(uint32_t us);
    bool backlightOn_;
};

#endif // ST7920DISPLAY_HPP