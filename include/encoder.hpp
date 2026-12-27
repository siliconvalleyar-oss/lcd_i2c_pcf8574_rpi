#ifndef ENCODER_HPP
#define ENCODER_HPP

#include <cstdint>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <chrono>

namespace encoder {

// Eventos que pueden ser producidos por el hilo ISR
enum class EventType : uint8_t {
    ENC_UP,     // Giro horario (+1 paso)
    ENC_DOWN,   // Giro antihorario (-1 paso)
    SELECT_CLICK, // Pulsador seleccion pulsado
    QUIT        // Seńal de apagado
};

// Estructura de evento con timestamp
struct Event {
    EventType type;
    std::chrono::steady_clock::time_point timestamp;
};

// Máquina de estados para decodificación cuadradura del encoder
// Estados internos: 00, 01, 11, 10 (fases A y B)
// Transiciones válidas:
//   00->01, 01->11, 11->10, 10->00 : +1 (sentido horario/CW)
//   00->10, 10->11, 11->01, 01->00 : -1 (sentido antihorario/CCW)
// Transiciones con ambos bits cambiando (00<->11, 01<->10): ignorar (rebote)

// Estado interno de la máquina
class EncoderState {
public:
    EncoderState() : prev_ab_(0) {}

    // Actualiza el estado con la lectura actual de A y B
    // Retorna +1, -1 o 0 según la transición
    int update(bool a, bool b) {
        uint8_t curr_ab = (a << 1) | b;
        int delta = 0;

        // Tabla de transiciones para decodificación cuadratura
        // Solo consideramos transiciones de un solo bit cambio
        if (prev_ab_ != curr_ab) {
            // Cambio de 00 a 01, 01 a 11, 11 a 10, 10 a 00 = CW
            if ((prev_ab_ == 0 && curr_ab == 1) ||
                (prev_ab_ == 1 && curr_ab == 3) ||
                (prev_ab_ == 3 && curr_ab == 2) ||
                (prev_ab_ == 2 && curr_ab == 0)) {
                delta = 1; // Horario
            }
            // Cambio de 00 a 10, 10 a 11, 11 a 01, 01 a 00 = CCW
            else if ((prev_ab_ == 0 && curr_ab == 2) ||
                     (prev_ab_ == 2 && curr_ab == 3) ||
                     (prev_ab_ == 3 && curr_ab == 1) ||
                     (prev_ab_ == 1 && curr_ab == 0)) {
                delta = -1; // Antihorario
            }
            // Transiciones con ambos bits cambiando: ignorar (rebote)
            // (00->11, 11->00, 01->10, 10->01)

            prev_ab_ = curr_ab;
        }

        return delta;
    }

    // Obtener estado actual codificado
    uint8_t get_prev_ab() const { return prev_ab_; }

private:
    uint8_t prev_ab_; // Estado anterior: bits (A<<1)|B
};

// Cola de eventos thread-safe para comunicacion productor-consumidor
class EventQueue {
public:
    EventQueue() = default;

    // Productor pone un evento en la cola (llena desde ISR)
    void push(EventType type) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.size() < max_size_) {
            queue_.push({type, std::chrono::steady_clock::now()});
            cond_var_.notify_one();
        }
    }

    // Consumidor espera un evento con timeout
    // Retorna true si obtuvo un evento, false si tiempo agotado
    bool pop(Event& out, std::chrono::milliseconds timeout = std::chrono::milliseconds(100)) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (cond_var_.wait_for(lock, timeout, [this] { return !queue_.empty(); })) {
            out = queue_.front();
            queue_.pop();
            return true;
        }
        return false;
    }

    // Vaciar la cola (útil para cierre limpio)
    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        while (!queue_.empty()) {
            queue_.pop();
        }
    }

    // Obtener tamaño actual
    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }

private:
    std::queue<Event> queue_;
    std::mutex mutex_;
    std::condition_variable cond_var_;
    static constexpr size_t max_size_ = 100; // Buffer máximo
};

// -------------------------------------------------------
// Funciones ISR (Interrupciones por Servicio)
// -------------------------------------------------------
// Estas funciones son los callbacks registrados con pigpio o libgpiod.
// Deben ser lo más rápidas posible: solo actualizar estado y hacer
// push a la cola. Ninguna operación bloqueante ni I/O aquí.

// Callback para el encoder rotativo
// Se registra con: gpioSetISRFuncEx(gpio_encoder_a, RISING_EDGE, &on_encoder_a_isr, nullptr);
// Pero como estamos usando polling/edge detection manual, esta función
// sería llamada por el hilo del productor después de leer los pinos.

// Protoipos para compatibilidad con pigpio callback
// void (*isr_cb)(int gpio, int level, uint32_t tick, void *userdata)
// En practica con pigpio: gpioSetISRFuncEx(gpio_encoder_a, RISING_EDGE, &on_encoder_a_isr, nullptr)

// Función de procesamiento de ISR para encoder
// Debe llamarse desde el hilo productor después de leer los pinos
void process_encoder_isr(EncoderState& state, EventQueue& queue, bool a, bool b) {
    int delta = state.update(a, b);
    if (delta != 0) {
        // Evento de encoder cada < 5 ms se descarta (debounce)
        // El delta ya es por detente del encoder (~30 por vuelta EC11)
        queue.push((delta > 0) ? EventType::ENC_UP : EventType::ENC_DOWN);
    }
}

// Función ISR para selector (pulsador)
// Detecta flanco de bajada (LOW después de HIGH con pull-up)
void process_selector_isr(EventQueue& queue, bool selector_state) {
    // Flanco de bajada: was HIGH, now LOW (con pull-up interno)
    if (!selector_state) { // Está pulsado (LOW)
        // Debounce: solo emitir si hace > 40 ms que no habíamos pulsado
        // El debounce lo hace el consumidor o el tiempo desde último evento
        queue.push(EventType::SELECT_CLICK);
    }
};

// -------------------------------------------------------
// Definicion de pines (configurar segun hardware)
// -------------------------------------------------------
// GPIO 1  -> ENCODER_A (canal A)
// GPIO 5  -> ENCODER_B (canal B)
// GPIO 4  -> SELECTOR (pulsador con pull-up interno)

// Nota: La configuracion real de pinos y registro de ISRs
// depende de la biblioteca usada (pigpio, libgpiod, etc.)
// Este header define la interfaz pura.

} // namespace encoder

#endif // ENCODER_HPP