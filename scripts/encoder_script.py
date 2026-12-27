#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Manejo de encoder rotativo + selector para Raspberry Pi
# Usa libreria gpiozero (preferida)

from gpiozero import Button, RotaryEncoder
import time
import sys

# ============================================================
# DEFINICION DE CONSTANTES (pines y tiempos)
# ============================================================
# Asignacion de pines segun contexto:
ENCODER_A = 1   # GPIO 1 -> Canal A del encoder
ENCODER_B = 5   # GPIO 5 -> Canal B del encoder
SELECTOR  = 4   # GPIO 4 -> Pulsador del encoder (activo LOW)

# Tiempos de debounce (en segundos)
DEBOUNCE_ENCODER = 0.005   # 5 ms para encoder (no usado directamente en gpiozero)
DEBOUNCE_SELECTOR = 0.05   # 50 ms para pulsador

# Contador incremental global
counter = 0

# ============================================================
# INICIALIZACION DE GPIO CON PULL-UP
# ============================================================

# Encoder rotativo usando GPIO 1 y GPIO 5
# gpiozero RotaryEncoder detecta automaticamente el sentido
# segun la conexion de los pines A y B
encoder = RotaryEncoder(ENCODER_A, ENCODER_B,
    # gpiozero activa pull-up interno por defecto en estos pines
)

# Selector (pulsador) - activo LOW, pull-up interno explicito
selector = Button(
    SELECTOR,
    pull_up=True,           # Activa pull-up interno de 3.3V
    bounce_time=DEBOUNCE_SELECTOR  # Debounce de 50ms para evitar rebotes
)

# ============================================================
# VARIABLES GLOBALES
# ============================================================
counter = 0  # Contador incremental de giros del encoder

# ============================================================
# CALLBACKS PARA EVENTOS (SIN SLEEPS BLOQUEANTES)
# ============================================================

def on_clockwise():
    """Callback automático cuando encoder gira sentidos de las agujas del reloj"""
    global counter
    counter += 1
    print("ENCODER -> +1")
    # Se dispara una vez por cada detente del encoder (~30 por vuelta EC11)

def on_counterclockwise():
    """Callback automático cuando encoder gira sentido contrario a las agujas del reloj"""
    global counter
    counter -= 1
    print("ENCODER -> -1")

def on_selector_press():
    """Callback automático cuando se presiona el selector (pulsador)"""
    global counter
    counter = 0  # Resetear contador al presionar selector
    print("SELECT -> CLICK")
    # Emitir un evento unico de "click" por pulsacion

def on_selector_release():
    """Callback opcional cuando se suelta el selector"""
    print("SELECT -> RELEASE")

# ============================================================
# CONEXION DE EVENTOS AL ENCODER Y SELECTOR
# ============================================================

# Conectar callbacks al encoder rotativo
# Estos se disparan automaticamente al detectar flanco
encoder.when_rotated_clockwise = on_clockwise
encoder.when_rotated_counter_clockwise = on_counterclockwise

# Conectar callbacks al selector (pulsador)
selector.when_pressed = on_selector_press
selector.when_released = on_selector_release

# ============================================================
# FUNCIONES AUXILIARES
# ============================================================

def leer_encoder():
    """Retorna el contador actual de giros del encoder"""
    return counter

def leer_selector():
    """Retorna True si el selector esta presionado (LOW), False en reposo (HIGH)"""
    return not selector.is_pressed  # Button: is_pressed es True cuando LOW (con pull-up)

# ============================================================
# LOOP PRINCIPAL
# ============================================================

def main():
    print("=== Encoder Rotativo + Seleccion GPIO 1, 5, 4 ===")
    print("Gire el encoder: +1 / -1 cada detente (~30 por vuelta)")
    print("Presione el selector: CLICK (resetea contador a 0)")
    print("Presione Ctrl+C para salir")
    print()
    
    try:
        # El loop principal mantiene el programa corriendo
        # Los eventos se disparan automaticamente por gpiozero
        while True:
            time.sleep(0.1)  # Pequena pausa para estabilidad del sistema
            # Los callbacks ya se dispararon automaticamente
            # Opcional: imprimir estado cada segundo
            # print(f"Contador: {counter}")
            
    except KeyboardInterrupt:
        print("\nSaliendo del programa...")
        # Limpiar y liberar recursos
        encoder.close()
        selector.close()
        sys.exit(0)

if __name__ == "__main__":
    main()

# ============================================================
# INSTRUCCIONES DE INSTALACION Y VALIDACION
# ============================================================
"""
PARA EJECUTAR EN RASPBERRY PI:

1. INSTALAR DEPENDENCIAS:
   sudo apt update
   sudo apt install python3-gpiozero
   # gpiozero depende de RPi.GPIO internamente, no se necesita instalacion adicional

2. CONEXIONES FISICAS (segun el contexto):
   - GPIO 1 (Pin 12 de header de Raspberry Pi) -> Canal A (A) del encoder EC11
   - GPIO 5 (Pin 29 de header) -> Canal B (B) del encoder EC11
   - GPIO 4 (Pin 7 de header) -> Pulsador (C) del encoder EC11
   - GND (Pin 6 u 9 de header) -> Comun (C) del encoder y pulsador

   El encoder EC11 tiene 5 pines:
   - A (canal A)
   - B (canal B)  
   - C (comun - a GND)
   - Opcional: Z (indice, a veces no soldado)
   - VCC (a veces conectado a 5V a traves de resistencia, pero aqui es pasivo)

3. FUNCIONAMIENTO EXPECTADO:
   - Cada giro completo del encoder EC11 produce ~30 detentes
   - Giro en un sentido -> "ENCODER -> +1" en consola
   - Giro en otro sentido -> "ENCODER -> -1" en consola
   - Cada pulsacion del boton -> "SELECT -> CLICK" en consola
   - El contador global se resetea a 0 al presionar el boton

4. VALIDACION:
   Al ejecutar el script:
   1. Girar el encoder una vuelta completa debe contar aproximadamente 30 detentes
   2. Cada giro debe producir exactamente un incremento o decremento, sin saltos dobles
   3. Cada pulsacion debe producir exactamente un "CLICK" y resetear el contador

5. OPCIONAL: Controlar el LCD display Despues de este script,
   usar el codigo C++ en bin/App o un script Python separado con smbus2/smbus
   para controlar el display I2C LCD2004 con backpack PCF8574.

6. INSTALAR smbus2 SI SE QUIERE AÑADIR CONTROL LCD DESPUÉS:
   sudo apt install python3-smbus2
   # o: pip3 install smbus2
"""
