#include "input.hpp"
#include "lcd.hpp"
#include "menu.hpp"

#include <csignal>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <string>
#include <unistd.h>

namespace {
// --- Configuracion del hardware (numeracion BCM) ---
constexpr unsigned PIN_A = 5;
constexpr unsigned PIN_B = 1;
constexpr unsigned PIN_SW = 4;
constexpr bool REVERSE = false;    // true si el giro va al reves
constexpr bool HALF_STEP = false;  // true si hacen falta 2 clicks por paso
constexpr const char* GPIO_CHIP = "/dev/gpiochip0";
constexpr const char* I2C_DEV = "/dev/i2c-1";
constexpr uint8_t LCD_ADDR = 0x27;

volatile std::sig_atomic_t running = 1;
void onSignal(int) { running = 0; }

std::string wallTime() {
    const std::time_t t = std::time(nullptr);
    char buf[9] = "";
    std::strftime(buf, sizeof(buf), "%H:%M:%S", std::localtime(&t));
    return buf;
}

// Escribe unicamente los caracteres que cambiaron.
void update(LCD& lcd, Frame& shown, const Frame& next) {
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
        GpioInput input(GPIO_CHIP, PIN_A, PIN_B, PIN_SW, REVERSE, HALF_STEP);
        LCD lcd(I2C_DEV, LCD_ADDR);
        lcd.init(); // deja la pantalla borrada

        Menu menu;
        Frame shown;
        shown.fill(std::string(20, ' '));
        bool light = true;

        while (running) {
            update(lcd, shown, menu.render(Clock::now(), wallTime()));

            for (const Input in : input.wait(50)) menu.handle(in, Clock::now());

            if (light != menu.backlight()) {
                light = menu.backlight();
                if (light) lcd.backlightOn(); else lcd.backlightOff();
            }
        }

        lcd.clear();
        lcd.writeString("Adios!");
        sleep(1);
        lcd.backlightOff();
        lcd.displayOff();
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
