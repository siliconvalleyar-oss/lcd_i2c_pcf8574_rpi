#include "lcd.hpp"
#include <iostream>
#include <chrono>
#include <thread>
#include <csignal>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#include <iomanip>
#include <sstream>
#include <ctime>
#include <string>
bool read_selector();

volatile sig_atomic_t running = 1;

void signalHandler(int) {
    running = 0;
}

void setTerminalRaw(bool enable) {
    static struct termios oldt = {};
    static bool initialized = false;

    if (enable) {
        if (!initialized) {
            tcgetattr(STDIN_FILENO, &oldt);
            initialized = true;
        }
        struct termios newt = oldt;
        newt.c_lflag &= ~(ICANON | ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    } else if (initialized) {
        tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    }
}

bool waitForKey(char& c, int timeout_ms) {
    struct pollfd pfd = { STDIN_FILENO, POLLIN, 0 };
    int ret = poll(&pfd, 1, timeout_ms);
    if (ret > 0 && (pfd.revents & POLLIN)) {
        if (read(STDIN_FILENO, &c, 1) == 1) {
            return true;
        }
    }
    return false;
}

std::string currentTime() {
    auto now = std::chrono::system_clock::now();
    auto time_t_now = std::chrono::system_clock::to_time_t(now);
    std::stringstream ss;
    ss << std::put_time(std::localtime(&time_t_now), "%H:%M:%S");
    return ss.str();
}

// ============================================================
// ESTRUCTURA DEL ENCODER (basado en la lógica de Marlin)
// ============================================================

class RotaryEncoder {
public:
    RotaryEncoder() : old_pos(0), last_debounce_ms(0) {}

    int update(bool a, bool b) {
        uint8_t pos = (a ^ b) | (a << 1);
        int delta = 0;
        auto now = std::chrono::steady_clock::now();
        int elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() - last_debounce_ms;
        if (elapsed_ms < 5) return 0;
        if (pos != old_pos) {
            delta = (pos - old_pos + 4 + 1) % 4 - 1;
            if (delta == 2) delta = 0;
            if (delta != 0) {
                old_pos = pos;
                last_debounce_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
                return delta;
            }
        }
        return 0;
    }

    uint8_t get_old_pos() const { return old_pos; }

private:
    uint8_t old_pos;
    int last_debounce_ms;
};

// Hardware read simulations (for debugging in this environment)
bool read_gpio_a() {
    static bool state = true;
    static int c = 0;
    if (c++ % 50 == 0) state = !state;
    return state;
}

bool read_gpio_b() {
    static bool state = true;
    static int c = 0;
    if (c++ % 73 == 0) state = !state;
    return state;
}

bool read_gpio_sw() {
    static bool p = false;
    static int c = 0;
    if (c++ % 200 == 0) p = !p;
    return p;
}

void stable_delay(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// ============================================================
// FUNCIÓN PRINCIPAL - MENÚ CON ENCODER Y DEPURACIÓN
// ============================================================

int main() {
    std::signal(SIGINT, [](int){ running=0; });
    std::signal(SIGTERM, [](int){ running=0; });

    RotaryEncoder encoder;
    LCD lcd("/dev/i2c-1", 0x27);
    lcd.init(); lcd.backlightOn(); lcd.displayOn(); lcd.cursorOff(); lcd.blinkOff();

    int selected = 0; const int totalOptions = 5;
    const char* mainOptions[5] = {"1. Contador","2. Hora","3. Cronometro","4. Brillo","5. Contraste"};
    static bool backlightOn = true;
    enum MenuState { MAIN, COUNTER, STOPWATCH, HOUR, BRIGHTNESS, CONTRAST };
    MenuState currentMenu = MAIN;

    auto drawMainMenu = [&]() {
        lcd.clear();
        for (int i = 0; i < totalOptions; i++) {
            if (i == selected) lcd.writeString("> "); else lcd.writeString("  ");
            lcd.writeString(mainOptions[i]); lcd.setCursor(0, i);
        }
    };

    if (backlightOn) lcd.backlightOn(); else lcd.backlightOff();
    drawMainMenu(); stable_delay(1000);

    while (running) {
        int direction = encoder.update(read_gpio_a(), read_gpio_b());
        if (direction != 0) {
            selected += direction;
            if (selected < 0) selected = totalOptions - 1;
            if (selected >= totalOptions) selected = 0;
            #ifdef DEBUG_ENCODER
            std::cout << "[ENCODER] Giro " << (direction > 0 ? "horario" : "antihorario") << std::endl;
            #endif
            drawMainMenu(); stable_delay(200);
        }
        if (!read_selector()) {
            #ifdef DEBUG_ENCODER
            std::cout << "[SELECTOR] Pulsador presionado" << std::endl;
            #endif
            stable_delay(50);
            switch (currentMenu) {
                case MAIN: currentMenu = (MenuState)(selected + 1); break;
                case COUNTER: currentMenu = MAIN; selected = 0; drawMainMenu(); stable_delay(200); break;
                case STOPWATCH: currentMenu = MAIN; selected = 0; drawMainMenu(); stable_delay(200); break;
                case HOUR: {
                    #ifdef DEBUG_ENCODER
                    std::cout << "[HOUR] Mostrando hora..." << std::endl;
                    #endif
                    lcd.clear(); lcd.home(); lcd.writeString("Hora actual:"); lcd.setCursor(0,1); lcd.writeString(currentTime().c_str()); lcd.setCursor(0,2); lcd.writeString("Presione selector"); lcd.setCursor(0,3);
                    stable_delay(1000);
                    while (!read_selector() && running) stable_delay(20);
                    stable_delay(200);
                    lcd.clear(); currentMenu = MAIN; selected = 0; drawMainMenu();
                    break;
                }
                case BRIGHTNESS: backlightOn = !backlightOn; if (backlightOn) lcd.backlightOn(); else lcd.backlightOff(); stable_delay(100); currentMenu = MAIN; selected = 0; drawMainMenu(); break;
                case CONTRAST: currentMenu = MAIN; selected = 0; drawMainMenu(); stable_delay(200); break;
            }
            while (!read_selector() && running) stable_delay(20);
            stable_delay(100);
        }
        stable_delay(20);
    }

    lcd.clear(); lcd.home(); lcd.writeString("Adios!"); stable_delay(2000); lcd.backlightOff(); lcd.displayOff();
    return EXIT_SUCCESS;
}
bool read_selector() { return read_gpio_sw(); }
