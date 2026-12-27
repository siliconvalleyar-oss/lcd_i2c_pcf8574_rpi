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

class Encoder {
public:
    Encoder(int pinA, int pinB, int pinSwitch)
        : pinA_(pinA), pinB_(pinB), pinSwitch_(pinSwitch),
          lastStateA_(false), lastStateB_(false),
          lastDebounceTime_() {
        gpioA_.reset(new GPIO(pinA));
        gpioB_.reset(new GPIO(pinB));
        gpioSw_.reset(new GPIO(pinSwitch));
        lastStateA_ = gpioA_->read();
        lastStateB_ = gpioB_->read();
    }

    int readDirection() {
        bool stateA = gpioA_->read();
        bool stateB = gpioB_->read();

        // Debounce: solo procesar si han pasado >5ms desde último cambio
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastDebounceTime_).count();
        
        if (elapsed < 5) {
            return 0; // Demasiado pronto, ignorar
        }

        if (stateA != lastStateA_ || stateB != lastStateB_) {
            // Determinar dirección por el orden de los cambios del encoder cuadrado
            int delta = 0;
            if (stateA != lastStateA_) {
                // Cambio en A
                if (stateA != stateB) {
                    delta = 1; // Un sentido (ej. izquierda a derecha)
                } else {
                    delta = -1; // Otro sentido (derecha a izquierda)
                }
            } else if (stateB != lastStateB_) {
                // Cambio en B
                if (stateA != stateB) {
                    delta = -1; // Sentido inverso
                } else {
                    delta = 1; // Sentido directo
                }
            }

            if (delta != 0) {
                lastStateA_ = stateA;
                lastStateB_ = stateB;
                lastDebounceTime_ = now; // Resetear debounce
                return delta;
            }
        }
        return 0;
    }

    bool isSwitchPressed() const {
        return gpioSw_->read();
    }

private:
    int pinA_;
    int pinB_;
    int pinSwitch_;
    std::unique_ptr<GPIO> gpioA_;
    std::unique_ptr<GPIO> gpioB_;
    std::unique_ptr<GPIO> gpioSw_;
    bool lastStateA_;
    bool lastStateB_;
    std::chrono::steady_clock::time_point lastDebounceTime_;
};

int main() {
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    try {
        Encoder encoder(5, 1, 4);

        LCD lcd("/dev/i2c-1", 0x27);
        lcd.init();
        lcd.backlightOn();
        lcd.displayOn();
        lcd.cursorOff();
        lcd.blinkOff();

        int selected = 0;
        const int totalOptions = 5;

        // Las 5 opciones del menú principal
        const char* mainOptions[5] = {
            "1. Contador",
            "2. Hora",
            "3. Cronometro",
            "4. Brillo",
            "5. Contraste"
        };

        // Estado para el backlight del display
        static bool backlightOn = true;

        // Estado para saber qué menú estamos viendo
        enum MenuState { MAIN, COUNTER, STOPWATCH, HOUR, BRIGHTNESS, CONTRAST };
        MenuState currentMenu = MAIN;

        auto drawMainMenu = [&]() {
            lcd.clear();

            for (int i = 0; i < totalOptions; i++) {
                if (i == selected) {
                    lcd.writeString("> ");
                } else {
                    lcd.writeString("  ");
                }
                lcd.writeString(mainOptions[i]);
                lcd.setCursor(0, i);
            }
        };

        // Asegurar estado inicial de backlight
        if (backlightOn) {
            lcd.backlightOn();
        } else {
            lcd.backlightOff();
        }

        drawMainMenu();
        std::this_thread::sleep_for(std::chrono::milliseconds(1000)); // Mantener estable al inicio

        while (running) {
            int direction = encoder.readDirection();
            if (direction != 0) {
                selected += direction;
                if (selected < 0) selected = totalOptions - 1;
                if (selected >= totalOptions) selected = 0;
                // Solo redibujar si cambió la selección
                drawMainMenu();
                // Debounce más largo para evitar lecturas falsas rápidas
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }

            // Manejar entrada del switch en cada menú
            if (encoder.isSwitchPressed()) {
                // Pequeño debounce
                std::this_thread::sleep_for(std::chrono::milliseconds(50));

                switch (currentMenu) {
                    case MAIN:
                        // Entrar al menú seleccionado
                        currentMenu = (MenuState)(selected + 1); // 1=COUNTER, 2=HOUR, 3=STOPWATCH, 4=BRIGHTNESS, 5=CONTRAST
                        break;

                    case COUNTER:
                        // Salir del contador al presionar switch
                        currentMenu = MAIN;
                        selected = 0;
                        drawMainMenu();
                        std::this_thread::sleep_for(std::chrono::milliseconds(200));
                        break;

                    case STOPWATCH:
                        // Detener cronómetro y volver
                        currentMenu = MAIN;
                        selected = 0;
                        drawMainMenu();
                        std::this_thread::sleep_for(std::chrono::milliseconds(200));
                        break;

                    case HOUR:
                        // Mostrar hora actual y volver
                        {
                            lcd.clear();
                            lcd.home();
                            lcd.writeString("Hora actual:");
                            lcd.setCursor(0, 1);
                            lcd.writeString(currentTime().c_str());
                            // Tercera línea con instrucción
                            lcd.setCursor(0, 2);
                            lcd.writeString("Presione selector");
                            // Cuarta línea
                            lcd.setCursor(0, 3);
                            // Esperar switch para volver
                            while (encoder.isSwitchPressed() && running) {
                                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                            }
                            std::this_thread::sleep_for(std::chrono::milliseconds(300));
                            // Limpiar y regresar al menú principal
                            lcd.clear();
                            currentMenu = MAIN;
                            selected = 0;
                            drawMainMenu();
                        }
                        break;

                    case BRIGHTNESS:
                        // Alternar brillo persistentemente
                        backlightOn = !backlightOn;
                        if (backlightOn) {
                            lcd.backlightOn();
                        } else {
                            lcd.backlightOff();
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                        currentMenu = MAIN;
                        selected = 0;
                        drawMainMenu();
                        break;

                    case CONTRAST:
                        // Volver del contraste
                        currentMenu = MAIN;
                        selected = 0;
                        drawMainMenu();
                        std::this_thread::sleep_for(std::chrono::milliseconds(200));
                        break;
                }

                // Esperar hasta que se suelte el switch
                while (encoder.isSwitchPressed() && running) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }

            // Pequeña pausa para estabilidad - SIN redibujado constante cuando no hay entrada
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }

        lcd.clear();
        lcd.home();
        lcd.writeString("Adios!");
        std::this_thread::sleep_for(std::chrono::seconds(2));
        lcd.backlightOff();
        lcd.displayOff();

    } catch (const std::exception& e) {
        setTerminalRaw(false);
        std::cerr << "Error: " << e.what() << std::endl;
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
// ============================================================
// CLASE ROTARY ENCODER (basado en la lógica de Marlin)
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

// Lecturas simuladas de GPIO (para depuración)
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
