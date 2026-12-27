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
          lastStateA_(false), lastStateB_(false) {
        gpioA_.reset(new GPIO(pinA));
        gpioB_.reset(new GPIO(pinB));
        gpioSw_.reset(new GPIO(pinSwitch));
        lastStateA_ = gpioA_->read();
        lastStateB_ = gpioB_->read();
    }

    int readDirection() {
        bool stateA = gpioA_->read();
        bool stateB = gpioB_->read();

        if (stateA != lastStateA_ || stateB != lastStateB_) {
            int delta = 0;
            if (stateA != lastStateA_) {
                if (stateA != stateB) {
                    delta = 1;
                } else {
                    delta = -1;
                }
            } else if (stateB != lastStateB_) {
                if (stateA != stateB) {
                    delta = -1;
                } else {
                    delta = 1;
                }
            }

            if (delta != 0) {
                lastStateA_ = stateA;
                lastStateB_ = stateB;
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
        const int totalOptions = 4;

        auto drawMenu = [&]() {
            lcd.clear();
            lcd.home();
            lcd.writeString("=== Menu LCD ===");
            lcd.setCursor(0, 1);

            const char* options[4] = {
                "1. Contador",
                "2. Cronometro",
                "3. Brillo",
                "4. Contraste"
            };

            for (int i = 0; i < totalOptions; i++) {
                if (i == selected) {
                    lcd.writeString("> ");
                } else {
                    lcd.writeString("  ");
                }
                lcd.writeString(options[i]);
                lcd.setCursor(0, i + 2);
            }
        };

        drawMenu();

        while (running) {
            int direction = encoder.readDirection();
            if (direction != 0) {
                selected += direction;
                if (selected < 0) selected = totalOptions - 1;
                if (selected >= totalOptions) selected = 0;
                drawMenu();
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }

            if (encoder.isSwitchPressed()) {
                lcd.clear();
                lcd.home();
                lcd.writeString("Opcion seleccionada:");
                lcd.setCursor(0, 1);
                const char* options[4] = {
                    "1. Contador",
                    "2. Cronometro",
                    "3. Brillo",
                    "4. Contraste"
                };
                lcd.writeString(options[selected]);
                std::this_thread::sleep_for(std::chrono::milliseconds(800));

                switch (selected) {
                    case 0:
                        {
                            lcd.clear();
                            lcd.home();
                            lcd.writeString("Contador:");
                            int counter = 0;
                            while (running) {
                                lcd.setCursor(0, 1);
                                lcd.writeString("                ");
                                lcd.setCursor(0, 1);
                                lcd.writeString(std::to_string(counter));
                                counter++;
                                char key = 0;
                                if (waitForKey(key, 100)) {
                                    if (key == 'q' || key == 'Q' || key == 27) {
                                        running = 0;
                                        break;
                                    }
                                }
                            }
                            break;
                        }
                    case 1:
                        {
                            lcd.clear();
                            lcd.home();
                            lcd.writeString("Cronometro:");
                            int seconds = 0;
                            while (running) {
                                lcd.setCursor(0, 1);
                                lcd.writeString("                ");
                                int mins = seconds / 60;
                                int secs = seconds % 60;
                                char timeBuf[16];
                                snprintf(timeBuf, sizeof(timeBuf), "%1d:%02d", mins, secs);
                                lcd.setCursor(0, 1);
                                lcd.writeString(timeBuf);
                                seconds++;
                                char key = 0;
                                if (waitForKey(key, 100)) {
                                    if (key == 'q' || key == 'Q' || key == 27) {
                                        running = 0;
                                        break;
                                    }
                                }
                            }
                            break;
                        }
                    case 2:
                        {
                            lcd.clear();
                            lcd.home();
                            lcd.writeString("Brillo: Medio");
                            lcd.setCursor(0, 1);
                            lcd.writeString("Presione switch para cambiar");
                            lcd.backlightOn();
                            std::this_thread::sleep_for(std::chrono::milliseconds(300));
                            lcd.backlightOff();
                            std::this_thread::sleep_for(std::chrono::milliseconds(300));
                            break;
                        }
                    case 3:
                        {
                            lcd.clear();
                            lcd.home();
                            lcd.writeString("Contraste: Ajuste");
                            lcd.setCursor(0, 1);
                            lcd.writeString("Presione switch para cambiar");
                            std::this_thread::sleep_for(std::chrono::milliseconds(800));
                            break;
                        }
                }
                // Esperar hasta que se suelte el switch
                while (encoder.isSwitchPressed() && running) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(150));
                drawMenu();
            }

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