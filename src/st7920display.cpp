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

St7920Display::St7920Display(const char* chip, unsigned cs, unsigned clk, unsigned data)
    : gpioFd_(-1), cs_line_(cs), clk_line_(clk), data_line_(data), chip_name_(chip) {
    if (!initGpio(chip, cs, clk, data)) {
        throw std::runtime_error(
            std::string("Failed to initialize ST7920 GPIO on ") + chip);
    }
    // Valores iniciales: CS=1 (inactivo), CLK=0, DATA=0
    writeLine(cs_line_, true);
    writeLine(clk_line_, false);
    writeLine(data_line_, false);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

St7920Display::~St7920Display() {
    if (gpioFd_ >= 0) {
        writeLine(cs_line_, true);
        ::close(gpioFd_);
        gpioFd_ = -1;
    }
}

bool St7920Display::initGpio(const char* chip, unsigned cs, unsigned clk, unsigned data) {
    int fd = open(chip, O_RDWR);
    if (fd < 0) {
        throw std::runtime_error(std::string("Failed to open ") + chip + ": " + strerror(errno));
    }

    // Solicitar 3 líneas: CS, CLK, DATA como OUTPUT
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
        ::close(fd);
        throw std::runtime_error(std::string("Failed to request GPIO lines ") +
                                 std::to_string(cs) + "," + std::to_string(clk) + "," + std::to_string(data));
    }
    gpioFd_ = req.fd;
    (void)fd; // fd cerrado, las líneas son gestionadas por req.fd

    return true;
}

void St7920Display::writeLine(unsigned offset, bool value) {
    if (gpioFd_ < 0) throw std::runtime_error("GPIO not initialized");

    struct gpio_v2_line_values values;
    std::memset(&values, 0, sizeof(values));
    values.mask = 1u << offset;
    values.bits = value ? (1u << offset) : 0;

    int rc = ioctl(gpioFd_, GPIO_V2_LINE_SET_VALUES_IOCTL, &values);
    if (rc < 0) {
        throw std::runtime_error(std::string("Failed to set GPIO line ") + std::to_string(offset) + ": " + strerror(errno));
    }
}

void St7920Display::sendByte(uint8_t b) {
    // Enviar 8 bits LSB-first
    for (int i = 0; i < 8; ++i) {
        bool bit_val = (b >> i) & 1;
        writeLine(data_line_, bit_val);
        writeLine(clk_line_, true);
        std::this_thread::sleep_for(std::chrono::microseconds(1));
        writeLine(clk_line_, false);
        std::this_thread::sleep_for(std::chrono::microseconds(1));
    }
}

void St7920Display::sendCommand(uint8_t cmd) {
    // Protocolo modo serie ST7920: 3 bytes
    // 1er byte: sincronización 0xF8 (para comando)
    // 2do y 3er byte: nibble alto y bajo como 4 pulsos CLK cada uno

    writeLine(cs_line_, false);

    // Byte de sincronización 0xF8 para comando
    sendByte(0xF8);

    // Enviar nibble alto (4 bits superiores) - 4 pulsos CLK
    uint8_t high_nibble = (cmd >> 4) & 0x0F;
    for (int i = 0; i < 4; ++i) {
        writeLine(data_line_, (high_nibble >> i) & 1);
        writeLine(clk_line_, true);
        std::this_thread::sleep_for(std::chrono::microseconds(1));
        writeLine(clk_line_, false);
        std::this_thread::sleep_for(std::chrono::microseconds(1));
    }

    // Enviar nibble bajo (4 bits inferiores) - 4 pulsos CLK
    uint8_t low_nibble = cmd & 0x0F;
    for (int i = 0; i < 4; ++i) {
        writeLine(data_line_, (low_nibble >> i) & 1);
        writeLine(clk_line_, true);
        std::this_thread::sleep_for(std::chrono::microseconds(1));
        writeLine(clk_line_, false);
        std::this_thread::sleep_for(std::chrono::microseconds(1));
    }

    writeLine(cs_line_, true);

    // Delay post-trasmisión mínimo 72us
    std::this_thread::sleep_for(std::chrono::microseconds(72));
}

void St7920Display::sendData(uint8_t data) {
    // Protocolo modo serie ST7920 para datos: sync byte 0xFA
    writeLine(cs_line_, false);

    // Byte de sincronización 0xFA para datos
    sendByte(0xFA);

    // Enviar nibble alto - 4 pulsos CLK
    uint8_t high_nibble = (data >> 4) & 0x0F;
    for (int i = 0; i < 4; ++i) {
        writeLine(data_line_, (high_nibble >> i) & 1);
        writeLine(clk_line_, true);
        std::this_thread::sleep_for(std::chrono::microseconds(1));
        writeLine(clk_line_, false);
        std::this_thread::sleep_for(std::chrono::microseconds(1));
    }

    // Enviar nibble bajo - 4 pulsos CLK
    uint8_t low_nibble = data & 0x0F;
    for (int i = 0; i < 4; ++i) {
        writeLine(data_line_, (low_nibble >> i) & 1);
        writeLine(clk_line_, true);
        std::this_thread::sleep_for(std::chrono::microseconds(1));
        writeLine(clk_line_, false);
        std::this_thread::sleep_for(std::chrono::microseconds(1));
    }

    writeLine(cs_line_, true);

    std::this_thread::sleep_for(std::chrono::microseconds(72));
}

void St7920Display::init() {
    // Secuencia de inicialización ST7920 modo serie
    writeLine(cs_line_, false);
    sendByte(0x30);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    sendByte(0x30);
    std::this_thread::sleep_for(std::chrono::microseconds(100));
    sendByte(0x30);
    std::this_thread::sleep_for(std::chrono::microseconds(100));
    writeLine(cs_line_, true);

    sendCommand(0x0C); // Display ON, cursor OFF, blink OFF

    sendCommand(0x01); // Clear display
    std::this_thread::sleep_for(std::chrono::milliseconds(2));

    sendCommand(0x06); // Entry mode: increment, no shift
}

void St7920Display::clear() {
    sendCommand(0x01);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
}

void St7920Display::setCursor(uint8_t col, uint8_t row) {
    col = std::min(col, uint8_t(15));
    row = std::min(row, uint8_t(3));

    uint8_t addr;
    switch (row) {
        case 0: addr = 0x80; break;
        case 1: addr = 0x90; break;
        case 2: addr = 0x88; break;
        case 3: addr = 0x98; break;
        default: addr = 0x80;
    }
    addr |= col;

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
    (void)this;
}

void St7920Display::backlightOff() {
    (void)this;
}

void St7920Display::displayOn() {
    sendCommand(0x0C);
}

void St7920Display::displayOff() {
    sendCommand(0x08);
}