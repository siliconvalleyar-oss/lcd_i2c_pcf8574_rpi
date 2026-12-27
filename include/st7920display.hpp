#ifndef ST7920DISPLAY_HPP
#define ST7920DISPLAY_HPP

#include "display.hpp"
#include <cstdint>
#include <string>

class St7920Display : public Display {
public:
    // Números de línea GPIO por defecto (BCM): 9=CS, 11=CLK, 10=DATA
    // Según conexión física: pin PSB a GND para modo serie
    static constexpr const char* DEFAULT_CHIP = "/dev/gpiochip0";
    static constexpr unsigned DEFAULT_CS = 9;      // Chip Select
    static constexpr unsigned DEFAULT_CLK = 11;    // Clock
    static constexpr unsigned DEFAULT_DATA = 10;   // Data/MOSI

    // Constructor con GPIO opcionales
    St7920Display(const char* chip = DEFAULT_CHIP,
                  unsigned cs = DEFAULT_CS,
                  unsigned clk = DEFAULT_CLK,
                  unsigned data = DEFAULT_DATA);
    virtual ~St7920Display();

    // Estado del display
    int getWidth() const override { return 128; }
    int getHeight() const override { return 64; }
    std::string getModel() const override { return "ST7920-128x64"; }

    void init() override;
    void clear() override;
    void setCursor(uint8_t col, uint8_t row) override;
    void writeChar(char c) override;
    void writeString(const std::string& str) override;
    void backlightOn() override;
    void backlightOff() override;
    void displayOn() override;
    void displayOff() override;

private:
    // Números de GPIO y file descriptor - order importan para advertencias
    int gpioFd_ = -1;
    unsigned cs_line_ = DEFAULT_CS;
    unsigned clk_line_ = DEFAULT_CLK;
    unsigned data_line_ = DEFAULT_DATA;
    const char* chip_name_ = DEFAULT_CHIP;

    // Métodos privados
    bool initGpio(const char* chip, unsigned cs, unsigned clk, unsigned data);
    void writeLine(unsigned offset, bool value);
    void sendByte(uint8_t b);
    void sendCommand(uint8_t cmd);
    void sendData(uint8_t data);
};

#endif // ST7920DISPLAY_HPP
