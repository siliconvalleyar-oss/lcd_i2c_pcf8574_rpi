#include "menu.hpp"

#include <algorithm>
#include <cstdio>

std::vector<std::string> Menu::items() const {
    switch (page_) {
        case Page::Main:
            return {"1. Contador", "2. Hora", "3. Cronometro", "4. Brillo", "5. Contraste"};
        case Page::Counter:
            return {editing_ ? "Gire y pulse OK" : "Ajustar valor", "Reiniciar", "Volver"};
        case Page::Stopwatch:
            return {running_ ? "Pausar" : "Iniciar", "Reiniciar", "Volver"};
        case Page::Light:
            return {backlight_ ? "Apagar luz" : "Encender luz", "Volver"};
        case Page::Hour:
        case Page::Contrast:
            return {"Volver"};
    }
    return {};
}

void Menu::open(Page page) {
    if (page_ == Page::Main) {
        mainCursor_ = cursor_;
        mainTop_ = top_;
    }
    page_ = page;
    editing_ = false;
    cursor_ = page == Page::Main ? mainCursor_ : 0;
    top_ = page == Page::Main ? mainTop_ : 0;
}

Clock::duration Menu::elapsed(Clock::time_point now) const {
    return accumulated_ + (running_ ? now - started_ : Clock::duration::zero());
}

void Menu::handle(Input in, Clock::time_point now) {
    if (in == Input::Press) {
        activate(now);
        return;
    }
    const int delta = in == Input::Down ? 1 : -1;
    if (editing_) {
        counter_ = std::clamp(counter_ + delta, -9999, 9999); // giro "abajo" (horario) suma
        return;
    }
    const int last = static_cast<int>(items().size()) - 1;
    cursor_ = std::clamp(cursor_ + delta, 0, last);
    if (page_ == Page::Main) { // desplazamiento: 4 filas visibles
        if (cursor_ < top_) top_ = cursor_;
        if (cursor_ > top_ + 3) top_ = cursor_ - 3;
    }
}

void Menu::activate(Clock::time_point now) {
    const bool isLast = cursor_ == static_cast<int>(items().size()) - 1;
    switch (page_) {
        case Page::Main: {
            static constexpr Page PAGES[] = {Page::Counter, Page::Hour, Page::Stopwatch,
                                             Page::Light, Page::Contrast};
            open(PAGES[cursor_]);
            break;
        }
        case Page::Counter:
            if (isLast) open(Page::Main);
            else if (cursor_ == 0) editing_ = !editing_;
            else counter_ = 0;
            break;
        case Page::Stopwatch:
            if (isLast) {
                open(Page::Main);
            } else if (cursor_ == 0) {
                if (running_) accumulated_ = elapsed(now);
                else started_ = now;
                running_ = !running_;
            } else {
                accumulated_ = Clock::duration::zero();
                started_ = now;
            }
            break;
        case Page::Light:
            if (isLast) open(Page::Main);
            else backlight_ = !backlight_;
            break;
        case Page::Hour:
        case Page::Contrast:
            open(Page::Main);
            break;
    }
}

Frame Menu::render(Clock::time_point now, const std::string& wallTime) const {
    Frame f;
    const auto list = items();
    int firstRow = 1; // en submenus la fila 0 es el titulo

    switch (page_) {
        case Page::Main:
            firstRow = 0;
            break;
        case Page::Counter:
            f[0] = "CONTADOR: " + std::to_string(counter_);
            break;
        case Page::Hour:
            f[0] = "HORA ACTUAL";
            f[1] = "      " + wallTime;
            firstRow = 3;
            break;
        case Page::Stopwatch: {
            const long long tenths =
                std::chrono::duration_cast<std::chrono::milliseconds>(elapsed(now)).count() / 100;
            char buf[32];
            std::snprintf(buf, sizeof(buf), "CRONO: %02lld:%02lld.%lld",
                          tenths / 600, (tenths / 10) % 60, tenths % 10);
            f[0] = buf;
            break;
        }
        case Page::Light:
            f[0] = std::string("LUZ: ") + (backlight_ ? "ENCENDIDA" : "APAGADA");
            break;
        case Page::Contrast:
            f[0] = "CONTRASTE";
            f[1] = "Ajuste el tornillo";
            f[2] = "del modulo I2C";
            firstRow = 3;
            break;
    }

    for (int row = firstRow; row < 4; ++row) {
        const int idx = top_ + row - firstRow;
        if (idx < static_cast<int>(list.size())) {
            f[static_cast<size_t>(row)] =
                (idx == cursor_ ? "> " : "  ") + list[static_cast<size_t>(idx)];
        }
    }
    for (auto& line : f) line.resize(20, ' ');
    return f;
}
