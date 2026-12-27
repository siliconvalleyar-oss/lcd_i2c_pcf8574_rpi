#include "st7920display.hpp"
#include <stdexcept>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <linux/gpio.h>
#include <sys/ioctl.h>
#include <chrono>
#include <thread>
#include <iostream>

St7920Display::St7920Display(const char* chip, unsigned cs, unsigned clk, unsigned data)
    : gpioFd_(-1), cs_line_(cs), clk_line_(clk), data_line_(data), chip_name_(chip), cs_active_low_(false) {
    if (!initGpio(chip, cs, clk, data)) {
        throw std::runtime_error(std::string("Failed to initialize ST7920 GPIO on ") + chip);
    }
    writeAll(true, false, false);
    delayUs(40000);
}

St7920Display::~St7920Display() {
    if (gpioFd_ >= 0) {
        writeAll(true, false, false);
        ::close(gpioFd_);
        gpioFd_ = -1;
    }
}

bool St7920Display::initGpio(const char* chip, unsigned cs, unsigned clk, unsigned data) {
    int fd = open(chip, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        std::cerr << "Warning: Failed to open GPIO chip " << chip << ": " << strerror(errno) << std::endl;
        return false;
    }
    struct gpio_v2_line_request req;
    std::memset(&req, 0, sizeof(req));
    req.offsets[0] = cs;
    req.offsets[1] = clk;
    req.offsets[2] = data;
    req.num_lines = 3;
    req.event_buffer_size = 0;
    std::strncpy(req.consumer, "st7920", sizeof(req.consumer) - 1);
    req.config.flags = GPIO_V2_LINE_FLAG_OUTPUT;
    int rc = ioctl(fd, GPIO_V2_GET_LINE_IOCTL, &req);
    if (rc < 0) {
        std::cerr << "Warning: GPIO request failed: " << strerror(errno) << std::endl;
        ::close(fd);
        return false;
    }
    ::close(fd);
    gpioFd_ = req.fd;
    cs_line_ = cs;
    clk_line_ = clk;
    data_line_ = data;
    chip_name_ = chip;
    std::cerr << "Info: ST7920 GPIO initialized on " << chip << " CS=" << cs << " CLK=" << clk << " DATA=" << data << std::endl;
    return true;
}

void St7920Display::writeAll(bool cs, bool clk, bool data) {
    if (gpioFd_ < 0) return;
    struct gpio_v2_line_values values;
    std::memset(&values, 0, sizeof(values));
    values.mask = (1u << cs_line_) | (1u << clk_line_) | (1u << data_line_);
    uint32_t cs_val = cs_active_low_ ? (!cs ? 1u : 0u) << cs_line_ : (cs ? 1u : 0u) << cs_line_;
    uint32_t clk_val = (clk ? 1u : 0u) << clk_line_;
    uint32_t data_val = (data ? 1u : 0u) << data_line_;
    values.bits = cs_val | clk_val | data_val;
    int rc = ioctl(gpioFd_, GPIO_V2_LINE_SET_VALUES_IOCTL, &values);
    if (rc < 0) std::cerr << "Warning: Fallo writeAll: " << strerror(errno) << std::endl;
}

void St7920Display::setCs(bool state) { writeAll(state, false, false); }
void St7920Display::setClk(bool state) { writeAll(false, state, false); }
void St7920Display::setData(bool state) { writeAll(false, false, state); }

void St7920Display::sendByteMSBfirst(uint8_t b) {
    for (int i = 7; i >= 0; --i) {
        bool bit_val = (b >> i) & 1;
        setData(bit_val);
        setClk(true);
        delayUs(T_HALF_US);
        setClk(false);
        delayUs(T_HALF_US);
    }
}

void St7920Display::sendFrame(uint8_t sync, uint8_t payload) {
    setCs(true);
    delayUs(T_HALF_US);
    sendByteMSBfirst(sync);
    sendByteMSBfirst(payload & 0xF0);
    sendByteMSBfirst((payload << 4) & 0xF0);
    delayUs(T_HALF_US);
    setCs(false);
    delayUs(80);
}

void St7920Display::sendCmd(uint8_t payload) { sendFrame(0xF8, payload); }
void St7920Display::sendData(uint8_t payload) { sendFrame(0xFA, payload); }

void St7920Display::init() {
    delayUs(10000);
    sendCmd(0x30); delayUs(10000);
    sendCmd(0x30); delayUs(100);
    sendCmd(0x30); delayUs(100);
    sendCmd(0x0C); delayUs(100);
    sendCmd(0x01); delayUs(2000);
    sendCmd(0x06); delayUs(100);
}

void St7920Display::clear() { sendCmd(0x01); delayUs(2000); }

void St7920Display::setCursor(uint8_t col, uint8_t row) {
    const uint8_t DDRAM_BASE[4] = {0x80, 0x90, 0x88, 0x98};
    row &= 3;
    col &= 0x0F;
    sendCmd(DDRAM_BASE[row] | col);
}

void St7920Display::writeString(const std::string& str) {
    for (char c : str) writeChar(c);
}

void St7920Display::writeChar(char c) { sendData(c & 0xFF); }

void St7920Display::backlightOn() { (void)this; }
void St7920Display::backlightOff() { (void)this; }
void St7920Display::displayOn() { sendCmd(0x0C); }
void St7920Display::displayOff() { sendCmd(0x08); }

void St7920Display::delayUs(uint32_t us) { std::this_thread::sleep_for(std::chrono::microseconds(us)); }