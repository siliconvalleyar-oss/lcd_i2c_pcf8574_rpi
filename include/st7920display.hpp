#ifndef ST7920DISPLAY_HPP
#define ST7920DISPLAY_HPP

#include "display.hpp"
#include <cstdint>
#include <string>

// Configuración por defecto de GPIO (BCM numbering).
// Conectado tal como especifica el usuario:
//   GPIO 10 = DATA
//   GPIO 11 = SCLK (CLK)
//   GPIO 8  = CS (Chip Select)
// Advertencia: GPIO 8, 9, 10, 11 son los pines estándar SPI0 de Raspberry Pi.
// Si SPI0 está habilitado (raspi-config o dtparam=spi=on), puede haber conflictos.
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
    int gpioFd_ = -1;
    unsigned cs_line_ = DEFAULT_CS_PIO;
    unsigned clk_line_ = DEFAULT_CLK_PIO;
    unsigned data_line_ = DEFAULT_DATA_PIO;
    const char* chip_name_ = DEFAULT_CHIP;

    // Control de polaridad de CS: True = CS activo BAJO (LOW), False = CS activo ALTO (HIGH)
    // Por defecto False (activo HIGH), igual que el script Python por defecto (CS_ACTIVE_LOW = False)
    // Si la pantalla no muestra nada, probar con cs_active_low_ = True
    bool cs_active_low_ = false;

    // Delay base en microsegundos: el script Python usa 5 µs (T_HALF = 5e-6)
    // Para SCLK nominal ~100 kHz. Si no funciona, probar 10 o 20 µs.
    static constexpr uint32_t T_HALF_US = 5;

    // --- Métodos privados de GPIO ---
    bool initGpio(const char* chip, unsigned cs, unsigned clk, unsigned data);
    void writeAll(bool cs, bool clk, bool data);
    void setCs(bool state);
    void setClk(bool state);
    void setData(bool state);

    // --- Protocolo ST7920 modo serie idéntico al script Python ---
    // Cada comando/dato son 3 bytes (24 bits):
    //   Byte 0: sync (0xF8 para COMANDO, 0xFA para DATO)
    //   Byte 1: nibble alto del byte útil (bits 7..4)
    //   Byte 2: nibble bajo del byte útil (bits 7..4)
    // Order: MSB first (bit 7 primero), igual que el script Python
    void sendByteMSBfirst(uint8_t b);  // Envía 8 bits MSB first con delay T_HALF
    void sendFrame(uint8_t sync, uint8_t payload);  // 3 bytes: sync + 2 nibles + sleep(80us)
    void sendCmd(uint8_t payload);  // Llama a sendFrame(0xF8, payload) - incluye sleep(80us) interno
    void sendData(uint8_t payload);  // Llama a sendFrame(0xFA, payload) - incluye sleep(80us) interno

    // --- Utilidades ---
    void delayUs(uint32_t us);
};

#endif // ST7920DISPLAY_HPP