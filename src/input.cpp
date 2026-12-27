#include "input.hpp"

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <fcntl.h>
#include <linux/gpio.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
std::runtime_error sysError(const std::string& what) {
    return std::runtime_error(what + ": " + std::strerror(errno));
}
}

GpioInput::GpioInput(const std::string& chip, unsigned pinA, unsigned pinB, unsigned pinSw,
                     bool reverse, bool halfStep)
    : pinA_(pinA), pinB_(pinB), pinSw_(pinSw), reverse_(reverse), quad_(halfStep) {
    const int chipFd = ::open(chip.c_str(), O_RDONLY | O_CLOEXEC);
    if (chipFd < 0) throw sysError("No se pudo abrir " + chip);

    struct gpio_v2_line_request req;
    std::memset(&req, 0, sizeof(req));
    req.offsets[0] = pinA;
    req.offsets[1] = pinB;
    req.offsets[2] = pinSw;
    req.num_lines = 3;
    req.event_buffer_size = 256;
    std::strncpy(req.consumer, "menu-lcd", sizeof(req.consumer) - 1);
    req.config.flags = GPIO_V2_LINE_FLAG_INPUT | GPIO_V2_LINE_FLAG_BIAS_PULL_UP |
                       GPIO_V2_LINE_FLAG_EDGE_RISING | GPIO_V2_LINE_FLAG_EDGE_FALLING;
    // Antirrebote de 15 ms solo para el pulsador (bit 2 de la mascara).
    req.config.num_attrs = 1;
    req.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_DEBOUNCE;
    req.config.attrs[0].attr.debounce_period_us = 15000;
    req.config.attrs[0].mask = 1u << 2;

    const int rc = ::ioctl(chipFd, GPIO_V2_GET_LINE_IOCTL, &req);
    const int err = errno;
    ::close(chipFd);
    if (rc < 0) {
        errno = err;
        throw sysError("No se pudieron reservar los GPIO");
    }
    fd_ = req.fd;

    usleep(2000); // tiempo para que actuen las resistencias pull-up
    struct gpio_v2_line_values values;
    std::memset(&values, 0, sizeof(values));
    values.mask = 0x7;
    if (::ioctl(fd_, GPIO_V2_LINE_GET_VALUES_IOCTL, &values) < 0) {
        const int e = errno;
        ::close(fd_);
        errno = e;
        throw sysError("No se pudieron leer los GPIO");
    }
    a_ = values.bits & 1u;
    b_ = values.bits & 2u;
    quad_.reset(a_, b_);
}

GpioInput::~GpioInput() {
    if (fd_ >= 0) ::close(fd_);
}

std::vector<Input> GpioInput::wait(int timeoutMs) {
    std::vector<Input> actions;
    struct pollfd pfd = {fd_, POLLIN, 0};

    while (true) {
        const int ready = ::poll(&pfd, 1, timeoutMs);
        if (ready < 0 && errno != EINTR) throw sysError("poll");
        if (ready <= 0) return actions;

        struct gpio_v2_line_event events[32];
        const ssize_t n = ::read(fd_, events, sizeof(events));
        if (n < 0) throw sysError("read GPIO");

        for (size_t i = 0; i < static_cast<size_t>(n) / sizeof(events[0]); ++i) {
            const bool level = events[i].id == GPIO_V2_LINE_EVENT_RISING_EDGE;
            const unsigned pin = events[i].offset;
            if (pin == pinSw_) {
                if (!level) actions.push_back(Input::Press); // solo al pulsar
                continue;
            }
            if (pin == pinA_) a_ = level;
            if (pin == pinB_) b_ = level;
            int step = quad_.update(a_, b_);
            if (reverse_) step = -step;
            if (step != 0) actions.push_back(step > 0 ? Input::Down : Input::Up);
        }
        timeoutMs = 0; // vaciar lo que quede sin esperar
    }
}
