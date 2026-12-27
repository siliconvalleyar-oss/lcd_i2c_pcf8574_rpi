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

static constexpr uint32_t OUTPUT_MASK_3 = 0x7; // 3 líneas: CS, CLK, DATA

St7920Display::St7920Display(const char* chip, unsigned cs, unsigned clk, unsigned data)
    : gpioFd_(-1), cs_line_(cs), clk_line_(clk), data_line_(data), chip_name_(chip) {
    if (!initGpio(chip, cs, clk, data)) {
        throw std::runtime_error(
            std::string("Failed to initialize ST7920 GPIO on ") + chip);
    }
    // Valores iniciales seguros: CS=1 (inactivo), CLK=0, DATA=0
    writeAll(true, false, false);
    // Delay de estabilización pós power-on, mínimo 40ms según datasheet
    delayUs(40000);
}

St7920Display::~St7920Display() {
    if (gpioFd_ >= 0) {
        writeAll(true, false, false); // CS alto, CLK bajo, DATA bajo
        ::close(gpioFd_);
        gpioFd_ = -1;
    }
}

// GPIO_V2_GET_LINE_IOCTL necesita O_RDONLY
bool St7920Display::initGpio(const char* chip, unsigned cs, unsigned clk, unsigned data) {
    int fd = open(chip, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        std::cerr << "Warning: Failed to open GPIO chip " << chip << ": " << strerror(errno) << std::endl;
        return false;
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

    // Configurar todas como output
    req.config.flags = GPIO_V2_LINE_FLAG_OUTPUT;

    int rc = ioctl(fd, GPIO_V2_GET_LINE_IOCTL, &req);
    if (rc < 0) {
        std::cerr << "Warning: GPIO request failed: " << strerror(errno)
                  << " (SPI0 might be enabled; try alternative GPIO)" << std::endl;
        ::close(fd);
        return false;
    }
    // CERRAR el fd del chip: las líneas quedan 'propiedad' de req.fd
    ::close(fd);

    gpioFd_ = req.fd;
    cs_line_ = cs;
    clk_line_ = clk;
    data_line_ = data;
    chip_name_ = chip;

    std::cerr << "Info: ST7920 GPIO initialized on " << chip
              << " CS=" << cs << " CLK=" << clk << " DATA=" << data << std::endl;
    return true;
}

// Escribe los tres valores atómicamente con UN solo ioctl
void St7920Display::writeAll(bool cs, bool clk, bool data) {
    if (gpioFd_ < 0) return;

    struct gpio_v2_line_values values;
    std::memset(&values, 0, sizeof(values));
    // Prepara mask y bits para las 3 líneas en el orden: CS, CLK, DATA
    values.mask = (1u << cs_line_) | (1u << clk_line_) | (1u << data_line_);
    values.bits = ((cs ? 1u : 0u) << cs_line_)
                | ((clk ? 1u : 0u) << clk_line_)
                | ((data ? 1u : 0u) << data_line_);

    int rc = ioctl(gpioFd_, GPIO_V2_LINE_SET_VALUES_IOCTL, &values);
    if (rc < 0) {
        std::cerr << "Warning: Fallo writeAll: " << strerror(errno) << std::endl;
    }
}

// Establece CS (solo esa línea)
void St7920Display::setCs(bool state) {
    writeAll(state, false, false);
}

// setClk y setData son auxiliares internos
void St7920Display::setClk(bool state) {
    writeAll(false, state, false);
}

void St7920Display::setData(bool state) {
    writeAll(false, false, state);
}

// *** sendByte AQUÍ - debe estar antes de sendSyncByte ***
// Envía un byte LSB-first sobre CLK: por cada bit, DATA estable, pulso CLK alto-bajo
void St7920Display::sendByte(uint8_t b) {
    for (int i = 0; i < 8; ++i) {
        bool bit_val = (b >> i) & 1;
        setData(bit_val);
        setClk(true);
        delayUs(1);
        setClk(false);
        delayUs(1);
    }
}

// sendSyncByte DESPUÉS de sendByte
void St7920Display::sendSyncByte(uint8_t sync) {
    sendByte(sync);
}

void St7920Display::sendNibble(uint8_t nibble) {
    // Envía los 4 bits menos significativos como 4 pulsos CLK
    for (int i = 0; i < 4; ++i) {
        bool bit_val = (nibble >> i) & 1;
        setData(bit_val);
        setClk(true);
        delayUs(1);
        setClk(false);
        delayUs(1);
    }
}

void St7920Display::sendCommand(uint8_t cmd) {
    // Secuencia modo serie ST7920 para un comando:
    // 1. Byte sync 0xF8 (dentro lleva el RS=0 para comando)
    // 2. Nibble alto (4 bits superiores)
    // 3. Nibble bajo (4 bits inferiores)

    // Poner CS bajo (activo bajo) al inicio de la transmision
    setCs(false);

    // Byte de sync 0xF8 para comando
    sendSyncByte(0xF8);

    // Enviar nibble alto: (cmd >> 4) & 0x0F, desplazado a bits 7..4
    sendNibble((cmd >> 4) & 0x0F);

    // Enviar nibble bajo: cmd & 0x0F, desplazado a bits 7..4 (es decir, bits 3..0 del nibble)
    sendNibble(cmd & 0x0F);

    // CS alto (inactivo) al final
    setCs(true);

    // Delay post-trasmisión mínimo 72us según datasheet ST7920
    delayUs(72);
}

void St7920Display::sendData(uint8_t data) {
    // Secuencia modo serie ST7920 para datos:
    // 1. Byte sync 0xFA (dentro lleva RS=1 para dato)
    // 2. Nibble alto
    // 3. Nibble bajo

    // Poner CS bajo
    setCs(false);

    // Byte de sync 0xFA para datos
    sendSyncByte(0xFA);

    // Enviar nibble alto: (data >> 4) & 0x0F
    sendNibble((data >> 4) & 0x0F);

    // Enviar nibble bajo: data & 0x0F
    sendNibble(data & 0x0F);

    // CS alto
    setCs(true);

    // Delay post-trasmisión
    delayUs(72);
}

// Inicialización del ST7920 en modo serie
// Secuencia correcta (según datasheet):
//   1. Wait >= 40 ms tras power-on.
//   2. Enviar 0x30 tres veces con delays:
//       - Primera: 10 ms (wake-up)
//       - Segunda: 100 us
//       - Tercera: 100 us
//   3. 0x0C  (display ON, cursor OFF, blink OFF)
//   4. 0x01  (clear) y esperar >= 1.6 ms (usamos 2 ms).
//   5. 0x06  (entry mode: increment, no shift).
// NO enviar 0x20 ("4-bit mode"): es un comando de modo paralelo y no aplica en serie.
void St7920Display::init() {
    // Paso 2: 3x 0x30 con delays
    // El primer 0x30 necesita 10ms tras power-on; los siguientes solo 100us
    sendCommand(0x30); delayUs(10000);  // 10ms
    sendCommand(0x30); delayUs(100);     // 100us
    sendCommand(0x30); delayUs(100);     // 100us

    // Paso 3: Display ON
    sendCommand(0x0C);  // display ON, cursor OFF, blink OFF

    // Paso 4: Clear display
    sendCommand(0x01);  // clear
    delayUs(2000);      // >= 1.6ms, usamos 2ms

    // Paso 5: Entry mode set
    sendCommand(0x06);  // increment, no shift
}

// Limpia la pantalla (envía clear + espera)
void St7920Display::clear() {
    sendCommand(0x01);
    delayUs(2000); // >= 1.6ms
}

// Direccionamiento DDRAM del ST7920 modo texto:
//   fila 0 -> DDRADDR 0x80
//   fila 1 -> DDRADDR 0x90
//   fila 2 -> DDRADDR 0x88
//   fila 3 -> DDRADDR 0x98
// Solo hay 16 columnas visibles (0-15). Clamp a ese rango.
void St7920Display::setCursor(uint8_t col, uint8_t row) {
    // Clamp a 16 columnas (0-15) y 4 filas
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
    addr |= col; // OR con la columna

    sendCommand(addr);
}

// Escribe un solo carácter (envía datos al display)
void St7920Display::writeChar(char c) {
    sendData(static_cast<uint8_t>(c));
}

// Escribe una cadena completa
void St7920Display::writeString(const std::string& str) {
    for (char c : str) {
        writeChar(c);
    }
}

// Backlight: en la mayoría de módulos ST7920 la retroiluminación es
// hardware externo (transistores en pines A/K), no controlable por SW.
// Estos métodos son no-op pero documentamos el caso.
void St7920Display::backlightOn() {
    (void)this;
}

void St7920Display::backlightOff() {
    (void)this;
}

// displayOn / displayOff simplemente re-enviamos el comando 0x0C/0x08
void St7920Display::displayOn() {
    sendCommand(0x0C);
}

void St7920Display::displayOff() {
    sendCommand(0x08);
}

// Retardo en microsegundos
void St7920Display::delayUs(uint32_t us) {
    std::this_thread::sleep_for(std::chrono::microseconds(us));
}