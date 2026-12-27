#ifndef LCD_HPP
#define LCD_HPP

#include <cstdint>
#include <string>
#include <stdexcept>
#include <linux/i2c-dev.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <sstream>
#include <memory>

class GPIO {
public:
    explicit GPIO(int pin);
    ~GPIO();

    bool read() const;
    void exportPin();
    void unexportPin();
    void setPullUp(bool enable);

private:
    int pin_;
    std::string sysfsPath_;
    mutable std::ofstream valueFile_;
};

class LCD {
public:
    explicit LCD(const std::string& i2c_device, uint8_t address);
    ~LCD();

    void init();
    void clear();
    void home();
    void setCursor(uint8_t col, uint8_t row);
    void writeChar(char c);
    void writeString(const std::string& str);
    void createChar(uint8_t slot, const uint8_t* charmap);

    void displayOn();
    void displayOff();
    void cursorOn();
    void cursorOff();
    void blinkOn();
    void blinkOff();
    void backlightOn();
    void backlightOff();

    int getFd() const { return fd_; }

    static constexpr const char* const* getMenuOptions() {
        return MENU_OPTIONS;
    }

    static constexpr int getMenuOptionCount() {
        return 5;
    }

private:
    void i2cWrite(uint8_t data);
    void expanderWrite(uint8_t data);
    void pulseEnable(uint8_t data);
    void write4bits(uint8_t data);
    void send(uint8_t value, uint8_t mode);
    void command(uint8_t cmd);
    void write(uint8_t value);

    int fd_;
    uint8_t address_;
    uint8_t backlight_mask_;
    uint8_t display_control_;
    uint8_t display_function_;
    uint8_t display_mode_;
    uint8_t num_lines_;
    uint8_t row_offsets_[4];

    static constexpr uint8_t LCD_4BITMODE = 0x00;
    static constexpr uint8_t LCD_1LINE = 0x00;
    static constexpr uint8_t LCD_2LINE = 0x08;
    static constexpr uint8_t LCD_5x8DOTS = 0x00;
    static constexpr uint8_t LCD_5x10DOTS = 0x04;

    static constexpr uint8_t LCD_CLEARDISPLAY = 0x01;
    static constexpr uint8_t LCD_RETURNHOME = 0x02;
    static constexpr uint8_t LCD_ENTRYMODESET = 0x04;
    static constexpr uint8_t LCD_DISPLAYCONTROL = 0x08;
    static constexpr uint8_t LCD_CURSORSHIFT = 0x10;
    static constexpr uint8_t LCD_FUNCTIONSET = 0x20;
    static constexpr uint8_t LCD_SETCGRAMADDR = 0x40;
    static constexpr uint8_t LCD_SETDDRAMADDR = 0x80;

    static constexpr uint8_t LCD_ENTRYRIGHT = 0x00;
    static constexpr uint8_t LCD_ENTRYLEFT = 0x02;
    static constexpr uint8_t LCD_ENTRYSHIFTINCREMENT = 0x01;
    static constexpr uint8_t LCD_ENTRYSHIFTDECREMENT = 0x00;

    static constexpr uint8_t LCD_DISPLAYON = 0x04;
    static constexpr uint8_t LCD_DISPLAYOFF = 0x00;
    static constexpr uint8_t LCD_CURSORON = 0x02;
    static constexpr uint8_t LCD_CURSOROFF = 0x00;
    static constexpr uint8_t LCD_BLINKON = 0x01;
    static constexpr uint8_t LCD_BLINKOFF = 0x00;

    static constexpr uint8_t LCD_8BITMODE = 0x10;

    static constexpr uint8_t LCD_RS = 0x01;
    static constexpr uint8_t LCD_RW = 0x02;
    static constexpr uint8_t LCD_EN = 0x04;
    static constexpr uint8_t LCD_BACKLIGHT = 0x08;

    static constexpr uint32_t DELAY_ENABLE = 50;
    static constexpr uint32_t DELAY_CMD = 100;
    static constexpr uint32_t DELAY_CLEAR = 2000;
    static constexpr uint32_t DELAY_HOME = 2000;

    static constexpr int ENCODER_PIN_A = 1;
    static constexpr int ENCODER_PIN_B = 12;
    static constexpr int ENCODER_SWITCH = 22;

    static constexpr const char* MENU_OPTIONS[5] = {
        "1. Contador",
        "2. Cronometro",
        "3. Brillo",
        "4. Contraste",
        "5. Informacion"
    };
};

#endif