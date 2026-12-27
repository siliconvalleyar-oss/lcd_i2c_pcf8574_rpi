#include "input.hpp"
#include "lcd.hpp"
#include "menu.hpp"
#include "display.hpp"
#include "i2cdisplay.hpp"
#include "st7920display.hpp"

#include <csignal>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <string>
#include <unistd.h>

namespace {
constexpr unsigned PIN_A = 5;
constexpr unsigned PIN_B = 1;
constexpr unsigned PIN_SW = 4;
constexpr bool REVERSE = false;
constexpr bool HALF_STEP = false;
constexpr const char* GPIO_CHIP = "/dev/gpiochip0";
constexpr const char* I2C_DEV = "/dev/i2c-1";
constexpr uint8_t LCD_ADDR = 0x27;

// Configuración del display ST7920
constexpr bool USE_ST7920 = false; // Cambiar a true para usar ST7920

volatile std::sig_atomic_t running = 1;
void onSignal(int) { running = 0; }

std::string wallTime() {
    const std::time_t t = std::time(nullptr);
    char buf[9] = "";
    std::strftime(buf, sizeof(buf), "%H:%M:%S", std::localtime(&t));
    return buf;
}

// Escribe unicamente los caracteres que cambiaron.
void update(Display& lcd, Frame& shown, const Frame& next) {
    for (size_t row = 0; row < next.size(); ++row) {
        size_t col = 0;
        while (col < next[row].size()) {
            if (next[row][col] == shown[row][col]) { ++col; continue; }
            lcd.setCursor(static_cast<uint8_t>(col), static_cast<uint8_t>(row));
            while (col < next[row].size() && next[row][col] != shown[row][col]) {
                lcd.writeChar(next[row][col++]);
            }
        }
    }
    shown = next;
}
}

int main() {
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    try {
        // Crear el display adecuado según la configuración
        std::unique_ptr<Display> display;
#if USE_ST7920
        display = std::make_unique<St7920Display>();
#else
        display = std::make_unique<I2cDisplay>(I2C_DEV, LCD_ADDR);
#endif

        display->init();

        // Inicializar GPIO input para el encoder y botón
        GpioInput gpioInput(GPIO_CHIP, PIN_A, PIN_B, PIN_SW, REVERSE, HALF_STEP);

        Menu menu;
        Frame shown;
        shown.fill(std::string(display->getWidth(), ' '));
        bool light = true;

        // Inicializar backlight según tipo de display
        if (display->getModel() == "CFAH2004A-I2C") {
            display->backlightOn();
        }

        while (running) {
            update(*display, shown, menu.render(Clock::now(), wallTime()));

            for (const Input in : gpioInput.wait(50)) menu.handle(in, Clock::now());

            if (light != menu.backlight()) {
                light = menu.backlight();
                if (light) display->backlightOn(); else display->backlightOff();
            }
        }

        display->clear();
        display->writeString("Adios!");
        sleep(1);
        display->displayOff();
        display->backlightOff();
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}