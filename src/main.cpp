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
#include <memory>

namespace {
constexpr unsigned PIN_A = 2;//5;
constexpr unsigned PIN_B = 3;//1;
constexpr unsigned PIN_SW = 1;//4;
constexpr bool REVERSE = false;
constexpr bool HALF_STEP = false;
constexpr const char* GPIO_CHIP = "/dev/gpiochip0";
constexpr const char* I2C_DEV = "/dev/i2c-1";
constexpr uint8_t LCD_ADDR = 0x27;

// Configuración del display ST7920
constexpr bool USE_ST7920 = true; // true = ST7920, false = I2C

volatile std::sig_atomic_t running = 1;
void onSignal(int) { running = 0; }

std::string wallTime() {
    const std::time_t t = std::time(nullptr);
    char buf[9] = "";
    std::strftime(buf, sizeof(buf), "%H:%M:%S", std::localtime(&t));
    return buf;
}

// Escribe unicamente las celdas que cambiaron. Una celda es 1 caracter en el
// LCD I2C y 2 en el ST7920 (cada direccion de su DDRAM guarda un par).

// Escribe unicamente las celdas que cambiaron. Una celda es 1 caracter en el
// LCD I2C y 2 en el ST7920 (cada direccion de su DDRAM guarda un par).
void update(Display& lcd, Frame& shown, const Frame& next) {
    const size_t width = static_cast<size_t>(lcd.getWidth());
    const size_t cell = static_cast<size_t>(lcd.getCellWidth());
    for (size_t row = 0; row < next.size(); ++row) {
        size_t cursor = width; // posicion del cursor aun desconocida
        for (size_t col = 0; col < width; col += cell) {
            if (next[row].compare(col, cell, shown[row], col, cell) == 0) continue;
            if (col != cursor) {
                lcd.setCursor(static_cast<uint8_t>(col), static_cast<uint8_t>(row));
            }
            for (size_t i = 0; i < cell; ++i) lcd.writeChar(next[row][col + i]);
            cursor = col + cell;
        }
    }
    shown = next;
}
}

int main() {
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    try {
        // Crear el display, pero no fallar si no está disponible
        std::unique_ptr<Display> display;
        bool display_initialized = false;

        if constexpr (USE_ST7920) {
            try {
                display = std::make_unique<St7920Display>();
                display->init();
                display_initialized = true;
                std::cerr << "Display ST7920 inicializado" << '\n';
            } catch (const std::exception& e) {
                std::cerr << "Warning: ST7920 display init failed: " << e.what() << ". Display desactivado." << '\n';
            }
        } else {
            try {
                display = std::make_unique<I2cDisplay>(I2C_DEV, LCD_ADDR);
                display->init();
                display_initialized = true;
                std::cerr << "Display I2C inicializado" << '\n';
            } catch (const std::exception& e) {
                std::cerr << "Warning: I2C display init failed: " << e.what() << ". Continuing without display." << '\n';
            }
        }

        // Inicializar GPIO input de forma opcional
        std::unique_ptr<GpioInput> gpioInput;
        try {
            gpioInput = std::make_unique<GpioInput>(GPIO_CHIP, PIN_A, PIN_B, PIN_SW, REVERSE, HALF_STEP);
            std::cerr << "GPIO input inicializado" << '\n';
        } catch (const std::exception& e) {
            std::cerr << "Warning: GPIO input init failed: " << e.what() << ". Menú controlado por teclado simulado." << '\n';
        }

        Menu menu;
        Frame shown;
        shown.fill(std::string(20, ' ')); // mismo largo que las lineas del menu
        bool light = display_initialized; // Solo backlight si display activo

        // Inicializar backlight solo si display está disponible
        if (display_initialized && display->getModel() == "CFAH2004A-I2C") {
            display->backlightOn();
        }

        while (running) {
            // Solo actualizar display si está inicializado
            if (display_initialized) {
                update(*display, shown, menu.render(Clock::now(), wallTime()));
            } else {
                // Sin display: solo mostramos en consola
                std::cerr << "\r" << menu.render(Clock::now(), wallTime())[0] << std::flush;
            }

            // Manejar entrada - GPIO (botón y encoder)
            if (gpioInput) {
                // Wait for button presses and encoder events
                std::vector<Input> button_inputs = gpioInput->wait(50);
                for (const Input in : button_inputs) {
                    menu.handle(in, Clock::now());
                }
            } else {
                // Modo simulación: leer tecla Enter para seleccionar, flechas para navegar
                // Esto es solo para testing sin hardware
                usleep(10000);
            }

            // Manejar retroiluminación solo si display está disponible
            if (display_initialized && light != menu.backlight()) {
                light = menu.backlight();
                if (light) display->backlightOn(); else display->backlightOff();
            }
        }

        if (display_initialized) {
            display->clear();
            display->writeString("Adios!");
            sleep(1);
            display->displayOff();
            display->backlightOff();
        } else {
            std::cerr << "\nSaliendo..." << '\n';
        }
    } catch (const std::exception& e) {
        std::cerr << "Error crítico: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
