#include "display.hpp"
#include "lcd.hpp"
#include <memory>

class I2cDisplay : public Display {
public:
    I2cDisplay(const std::string& i2c_device, uint8_t address)
        : lcd_(std::make_unique<LCD>(i2c_device, address)) {}

    void init() override { lcd_->init(); }
    void clear() override { lcd_->clear(); }
    void setCursor(uint8_t col, uint8_t row) override { lcd_->setCursor(col, row); }
    void writeChar(char c) override { lcd_->writeChar(c); }
    void writeString(const std::string& str) override { lcd_->writeString(str); }
    void backlightOn() override { lcd_->backlightOn(); }
    void backlightOff() override { lcd_->backlightOff(); }
    void displayOn() override { lcd_->displayOn(); }
    void displayOff() override { lcd_->displayOff(); }
    int getWidth() const override { return 20; }
    int getHeight() const override { return 4; }
    std::string getModel() const override { return "CFAH2004A-I2C"; }

private:
    std::unique_ptr<LCD> lcd_;
};