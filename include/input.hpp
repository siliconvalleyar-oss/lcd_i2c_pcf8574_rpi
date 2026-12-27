#ifndef INPUT_HPP
#define INPUT_HPP

#include <cstdint>
#include <string>
#include <vector>

enum class Input { Up, Down, Press };

// Decodificador de cuadratura. Entrega como maximo un paso por "click" mecanico.
class Quadrature {
public:
    // halfStep = true para encoders que hacen 2 transiciones por click.
    explicit Quadrature(bool halfStep = false) : halfStep_(halfStep) {}

    void reset(bool a, bool b) { prev_ = code(a, b); accum_ = 0; }

    // Devuelve +1, -1 o 0.
    int update(bool a, bool b) {
        static constexpr int TABLE[16] = { 0, +1, -1,  0,
                                          -1,  0,  0, +1,
                                          +1,  0,  0, -1,
                                           0, -1, +1,  0};
        const unsigned curr = code(a, b);
        if (curr == prev_) return 0;
        accum_ += TABLE[(prev_ << 2) | curr];
        prev_ = curr;

        // Solo se decide al llegar a una posicion de reposo: los rebotes se anulan.
        const bool rest = curr == 3u || (halfStep_ && curr == 0u);
        if (!rest) return 0;
        const int threshold = halfStep_ ? 1 : 2;
        const int step = accum_ >= threshold ? 1 : (accum_ <= -threshold ? -1 : 0);
        accum_ = 0;
        return step;
    }

private:
    static unsigned code(bool a, bool b) { return (a ? 2u : 0u) | (b ? 1u : 0u); }
    bool halfStep_;
    unsigned prev_ = 3;
    int accum_ = 0;
};

// Encoder + pulsador mediante /dev/gpiochipN (API v2 del kernel, >= 5.10).
// El kernel guarda los flancos en una cola, por lo que no se pierden pasos
// mientras el programa escribe en el LCD.
class GpioInput {
public:
    GpioInput(const std::string& chip, unsigned pinA, unsigned pinB, unsigned pinSw,
              bool reverse, bool halfStep);
    ~GpioInput();
    GpioInput(const GpioInput&) = delete;
    GpioInput& operator=(const GpioInput&) = delete;

    // Espera hasta timeoutMs y devuelve todas las acciones pendientes.
    std::vector<Input> wait(int timeoutMs);

private:
    int fd_ = -1;
    unsigned pinA_, pinB_, pinSw_;
    bool a_ = true, b_ = true, reverse_;
    Quadrature quad_;
};

#endif
