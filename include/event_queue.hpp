#ifndef EVENT_QUEUE_HPP
#define EVENT_QUEUE_HPP

#include <cstdint>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <chrono>
#include <thread>

// Evento codificado para comunicación hilo productor -> hilo consumidor
enum class EventType : uint8_t {
    ENC_UP,      // Giro horario del encoder (+1 paso)
    ENC_DOWN,    // Giro antihorario del encoder (-1 paso)
    SELECT_CLICK, // Pulsador selector presionado (click)
    QUIT         // Señal de apagado solicitado
};

// Estructura completa del evento con timestamp
struct EncEvent {
    EventType type;        // Tipo de evento
    std::chrono::steady_clock::time_point timestamp; // Cuándo ocurrió
    uint32_t tick_count;   // Contador de ticks del encoder (opcional)
};

// Cola de eventos thread-safe para comunicacion entre hilos
//
// Invarianza: La cola es segura para usar desde múltiples hilos.
// Un solo hilo (productor) hace push, un solo hilo (consumidor) hace pop.
// El acceso está protegido por mutex y la condición variable notifica al
// consumidor cuando hay datos disponibles.
//
// Patrones de uso:
// - Productor (ISR/handler): push() + notify_one()
// - Consumidor: pop(timeout) con wait_for para permitir timeout/quit
//
// Thread-safety: push() y pop() son seguros para llamar desde hilos distintos.
// NOTA: No se deben llamar push() y pop() desde el mismo hilo simultáneamente
// sin sincronizacion adicional.

class EventQueue {
public:
    EventQueue(size_t max_size = 100)
        : max_size_(max_size), stop_(false) {}

    // Empuje un evento a la cola (llamado desde productor/ISR)
    // Retorna true si se pudo añadir, false si la cola está llena
    bool push(const EncEvent& event) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stop_) return false;
        if (static_cast<size_t>(queue_.size()) >= max_size_) {
            // Colilla llena: descarte o sobrescribe
            return false;
        }
        queue_.push(event);
        cond_var_.notify_one();
        return true;
    }

    // Extraer un evento de la cola (llamado desde consumidor)
    // Espera hasta 'timeout' si la cola está vacía
    // Retorna true si obtuvo un evento, false si tiempo agotado
    bool pop(EncEvent& out, std::chrono::milliseconds timeout = std::chrono::milliseconds(100)) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (cond_var_.wait_for(lock, timeout, [this] { return !queue_.empty() || stop_; })) {
            if (!queue_.empty()) {
                out = queue_.front();
                queue_.pop();
                return true;
            }
        }
        return false;
    }

    // Señalizar que no habrá más eventos (para cierre limpio)
    void set_stop() {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
        cond_var_.notify_all();
    }

    // Verificar si se ha solicitado detener
    bool is_stopped() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return stop_;
    }

    // Obtener tamaño actual de la cola
    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }

    // Vaciar completamente la cola (útil al iniciar o al cerrar)
    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        while (!queue_.empty()) {
            queue_.pop();
        }
    }

private:
    std::queue<EncEvent> queue_;       // Cola interna de eventos
    std::mutex mutex_;                 // Mutex para acceso thread-safe
    std::condition_variable cond_var_; // Notificación al consumidor
    size_t max_size_;                  // Tamaño máximo del buffer
    std::atomic<bool> stop_;           // Bandera para cierre ordenado
};

#endif // EVENT_QUEUE_HPP