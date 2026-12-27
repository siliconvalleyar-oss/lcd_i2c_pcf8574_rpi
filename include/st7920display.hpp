#ifndef ST7920DISPLAY_HPP
#define ST7920DISPLAY_HPP

#include "display.hpp"
#include <cstdint>
#include <string>

// Configuración por defecto de GPIO (BCM numbering) SEGÚN CONFIGURACIÓN DEL USUARIO:
//   GPIO 10 = DATA
//   GPIO 11 = SCLK (CLK)
//   GPIO 8  = CS (Chip Select)
// Advertencia: GPIO 8, 9, 10, 11 son los pines estándar SPI0 de Raspberry Pi.
// Si SPI0 está habilitado en raspi-config, es posible que haya conflictos.
// Se recomienda verificar que el driver SPI0 esté deshabilitado o usar GPIO alternativos.
static constexpr const char* DEFAULT_CHIP = "/dev/gpiochip0";
static constexpr unsigned DEFAULT_CS_PIO = 8;    // Chip Select - GPIO 8
static constexpr unsigned DEFAULT_CLK_PIO = 11;  // Clock   - GPIO 11 (SCLK)
static constexpr unsigned DEFAULT_DATA_PIO = 10; // Data       - GPIO 10

class St7920Display : public Display {
public:
    St7920Display(const char* chip = DEFAULT_CHIP,
                  unsigned cs = DEFAULT_CS_PIO,
                  unsigned clk = DEFAULT_CLK_PIO,
                  unsigned data = DEFAULT_DATA_PIO);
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
    // --- Members GPIO ---
    int gpioFd_ = -1;
    unsigned cs_line_ = DEFAULT_CS_PIO;
    unsigned clk_line_ = DEFAULT_CLK_PIO;
    unsigned data_line_ = DEFAULT_DATA_PIO;
    const char* chip_name_ = DEFAULT_CHIP;

    // --- Métodos privados de GPIO ---
    bool initGpio(const char* chip, unsigned cs, unsigned clk, unsigned data);
    void writeAll(bool cs, bool clk, bool data);
    void setCs(bool state);
    void setClk(bool state);
    void setData(bool state);

    // --- Protocolo de envío de bytes ---
    // Cada comando/dato son 3 bytes en modo serie ST7920:
    //   Byte 0: sync (0xF8=comando, 0xFA=dato)
    //   Byte 1: nibble alto (4 bits en bits 7..4)
    //   Byte 2: nibble bajo (4 bits en bits 7..4)
    void sendByte(uint8_t b);        // Envía 8 bits LSB-first con pulsos CLK
    void sendSyncByte(uint8_t sync); // Llama a sendByte con el byte de sync
    void sendNibble(uint8_t nibble); // Envía 4 pulsos CLK para un nibble
    void sendCommand(uint8_t cmd);
    void sendData(uint8_t data);

    // --- Métodos de inicialización y control ---
    void commandList();  // secuencia de 3x 0x30, 0x0C, 0x01, 0x06

    // --- Utilidades ---
    void delayUs(uint32_t us);
};

#endif // ST7920DISPLAY_HPP