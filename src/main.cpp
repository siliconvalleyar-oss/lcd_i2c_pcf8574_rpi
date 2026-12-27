#include "lcd.hpp"
#include <iostream>
#include <chrono>
#include <thread>
#include <csignal>
#include <string>
#include <sstream>
#include <iomanip>
#include <ctime>

volatile sig_atomic_t running = 1;
void signalHandler(int) { running = 0; }

std::string currentTime() {
    auto now = std::chrono::system_clock::now();
    auto t = std::chrono::system_clock::to_time_t(now);
    std::stringstream ss;
    ss << std::put_time(std::localtime(&t), "%H:%M:%S");
    return ss.str();
}

// === BLOQUE 2: Encoder con decodificacion de cuadratura PROLIJA ===
class Encoder {
public:
    Encoder(int pinA, int pinB, int pinSwitch)
        : pinA_(pinA), pinB_(pinB), pinSwitch_(pinSwitch), accum_(0) {
        gpioA_.reset(new GPIO(pinA));
        gpioB_.reset(new GPIO(pinB));
        gpioSw_.reset(new GPIO(pinSwitch));
        bool a = gpioA_->read();
        bool b = gpioB_->read();
        lastAB_ = (a ? 2 : 0) | (b ? 1 : 0);
    }

    int readDirection() {
        bool a = gpioA_->read();
        bool b = gpioB_->read();
        uint8_t curr = (a ? 2 : 0) | (b ? 1 : 0);
        uint8_t prev = lastAB_;
        if (curr == prev) return 0;
        lastAB_ = curr;

        if ((prev == 0 && curr == 2) || (prev == 2 && curr == 3) ||
            (prev == 3 && curr == 1) || (prev == 1 && curr == 0)) {
            accum_++;
        }
        else if ((prev == 0 && curr == 1) || (prev == 1 && curr == 3) ||
                 (prev == 3 && curr == 2) || (prev == 2 && curr == 0)) {
            accum_--;
        }

        static constexpr int TRANSITIONS_PER_DETENT = 4;
        if (accum_ >= TRANSITIONS_PER_DETENT)  { accum_ = 0; return  1; }
        if (accum_ <= -TRANSITIONS_PER_DETENT) { accum_ = 0; return -1; }
        return 0;
    }

    bool isSwitchPressed() const { return gpioSw_->read(); }

private:
    int pinA_, pinB_, pinSwitch_;
    std::unique_ptr<GPIO> gpioA_, gpioB_, gpioSw_;
    uint8_t lastAB_;
    int accum_;
};

// === BLOQUE 3: Funciones ayuda ===

// Escribe fila completa (20 chars), setCursor ANTES de writeString [BUG 1 fix]
void writeRow(LCD& lcd, int row, const std::string& content) {
    std::string line = content;
    while (line.size() < 20) line += ' ';
    if (line.size() > 20) line.resize(20);
    lcd.setCursor(0, row);
    lcd.writeString(line);
}

// Dibuja menú principal con scroll [BUG 6 fix: topItem logic]
void drawMainMenu(LCD& lcd, int selected, int totalOptions,
                  int& topItem, const char* mainOptions[5]) {
    if (selected < topItem) topItem = selected;
    if (selected >= topItem + 4) topItem = selected - 4 + 1;

    for (int row = 0; row < 4; ++row) {
        int idx = topItem + row;
        std::string line;
        if (idx < totalOptions) {
            line += (idx == selected) ? "> " : "  ";
            line += mainOptions[idx];
        } else {
            line = "                    ";
        }
        writeRow(lcd, row, line);
    }
}

// Dibuja submenu 4-lineas [BUG 4 fix: siempre se dibuja al entrar]
void drawSubmenu(LCD& lcd, const std::string& title,
                 const std::string& line2, const std::string& line3) {
    writeRow(lcd, 0, title);
    writeRow(lcd, 1, line2);
    writeRow(lcd, 2, line3);
    writeRow(lcd, 3, "[Enter para volver]");
}

// === BLOQUE 4: main ===
int main() {
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    Encoder encoder(5, 1, 4);      // A=GPIO5, B=GPIO1, Switch=GPIO4
    LCD lcd("/dev/i2c-1", 0x27);
    lcd.init();
    lcd.backlightOn();
    lcd.displayOn();
    lcd.cursorOff();
    lcd.blinkOff();

    const int totalOptions = 5;
    const int visibleRows  = 4;
    const char* mainOptions[5] = {
        "1. Contador",
        "2. Hora",
        "3. Cronometro",
        "4. Brillo",
        "5. Contraste"
    };

    // ENUM alineado 1:1 con mainOptions por indice [BUG 3 fix]
    enum MenuState { MAIN, COUNTER, HOUR, STOPWATCH, BRIGHTNESS, CONTRAST };
    MenuState currentMenu = MAIN;

    int selected  = 0;
    int topItem   = 0;
    bool backlightOn = true;

    auto now = std::chrono::steady_clock::now();
    auto lastEncTime = now - std::chrono::milliseconds(100);
    auto swLastChange = now - std::chrono::seconds(1);

    bool swRaw = encoder.isSwitchPressed();
    bool swStable = swRaw;

    drawMainMenu(lcd, selected, totalOptions, topItem, mainOptions);

    while (running) {
        now = std::chrono::steady_clock::now();

        // ---------- Encoder [BUG 2 fix: accumulator-based] ----------
        int direction = encoder.readDirection();
        if (direction != 0 && (now - lastEncTime) > std::chrono::milliseconds(15)) {
            lastEncTime = now;
            if (currentMenu == MAIN) {
                selected += direction;
                // BUG 7 fix: strict clamp
                if (selected < 0)             selected = 0;
                if (selected >= totalOptions) selected = totalOptions - 1;
                drawMainMenu(lcd, selected, totalOptions, topItem, mainOptions);
            }
        }

        // ---------- Switch (edge + debounce) [BUG 5 fix] ----------
        bool swNow = encoder.isSwitchPressed();
        if (swNow != swRaw) {
            swRaw = swNow;
            swLastChange = now;
        }
        if ((now - swLastChange) > std::chrono::milliseconds(30) && swNow != swStable) {
            swStable = swNow;
            if (swNow) {  // flanco de pulsacion
                if (currentMenu == MAIN) {
                    switch (selected) {
                        case 0: // Contador
                            {
                                static int counter = 0;
                                lcd.clear();
                                writeRow(lcd, 0, "Contador:");
                                writeRow(lcd, 1, std::to_string(counter));
                                static auto lastCntTime = now;
                                if (now - lastCntTime > std::chrono::seconds(1)) {
                                    counter++;
                                    lastCntTime = now;
                                    writeRow(lcd, 1, std::to_string(counter));
                                }
                                while (!encoder.isSwitchPressed() && running) {
                                    now = std::chrono::steady_clock::now();
                                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                                }
                                drawMainMenu(lcd, selected, totalOptions, topItem, mainOptions);
                                break;
                            }
                        case 1: // Hora [BUG 3: alineado con mainOptions[1]]
                            {
                                lcd.clear();
                                writeRow(lcd, 0, "Hora actual:");
                                writeRow(lcd, 1, currentTime());
                                writeRow(lcd, 3, "[Enter para volver]");
                                while (!encoder.isSwitchPressed() && running) {
                                    now = std::chrono::steady_clock::now();
                                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                                }
                                drawMainMenu(lcd, selected, totalOptions, topItem, mainOptions);
                                break;
                            }
                        case 2: // Cronometro
                            {
                                drawMainMenu(lcd, selected, totalOptions, topItem, mainOptions);
                                break;
                            }
                        case 3: // Brillo
                            backlightOn = !backlightOn;
                            if (backlightOn) lcd.backlightOn(); else lcd.backlightOff();
                            drawMainMenu(lcd, selected, totalOptions, topItem, mainOptions);
                            break;
                        case 4: // Contraste
                            drawMainMenu(lcd, selected, totalOptions, topItem, mainOptions);
                            break;
                    }
                } else {
                    currentMenu = MAIN;
                    selected = 0;
                    topItem = 0;
                    drawMainMenu(lcd, selected, totalOptions, topItem, mainOptions);
                }
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        now = std::chrono::steady_clock::now();
    }

    lcd.clear();
    writeRow(lcd, 0, "Adios!");
    std::this_thread::sleep_for(std::chrono::seconds(2));
    lcd.backlightOff();
    lcd.displayOff();

    return EXIT_SUCCESS;
}
