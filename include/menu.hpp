#ifndef MENU_HPP
#define MENU_HPP

#include "input.hpp"
#include <array>
#include <chrono>
#include <string>
#include <vector>

using Frame = std::array<std::string, 4>;
using Clock = std::chrono::steady_clock;

// Logica del menu, sin acceso al hardware.
class Menu {
public:
    void handle(Input in, Clock::time_point now);
    Frame render(Clock::time_point now, const std::string& wallTime) const;
    bool backlight() const { return backlight_; }

private:
    enum class Page { Main, Counter, Hour, Stopwatch, Light, Contrast };

    std::vector<std::string> items() const;
    void open(Page page);
    void activate(Clock::time_point now);
    Clock::duration elapsed(Clock::time_point now) const;

    Page page_ = Page::Main;
    int cursor_ = 0;
    int top_ = 0;
    int mainCursor_ = 0;
    int mainTop_ = 0;

    int counter_ = 0;
    bool editing_ = false;
    bool running_ = false;
    bool backlight_ = true;
    Clock::duration accumulated_{};
    Clock::time_point started_{};
};

#endif
