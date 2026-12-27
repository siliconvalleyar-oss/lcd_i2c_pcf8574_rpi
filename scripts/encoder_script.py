#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Manejo de encoder rotativo + selector + menu LCD I2C para Raspberry Pi
# Usa libreria gpiozero (encoder/selector) + smbus2 (LCD I2C)

from gpiozero import Button, RotaryEncoder
import smbus2
import time
import sys
import signal
import queue
import threading

# ============================================================
# TASK 1: CONSTANTES DEL DRIVER LCD (PCF8574/HD44780)
# ============================================================
# PCF8574 expander bits
LCD_RS          = 0x01
LCD_RW          = 0x02
LCD_EN          = 0x04
LCD_BACKLIGHT   = 0x08
LCD_NOBACKLIGHT = 0x00

# HD44780 comandos
LCD_CLEARDISPLAY    = 0x01
LCD_RETURNHOME      = 0x02
LCD_ENTRYMODESET    = 0x04
LCD_DISPLAYCONTROL  = 0x08
LCD_CURSORSHIFT     = 0x10
LCD_FUNCTIONSET     = 0x20
LCD_SETCGRAMADDR    = 0x40
LCD_SETDDRAMADDR    = 0x80

# HD44780 flags
LCD_ENTRYLEFT           = 0x02
LCD_ENTRYRIGHT          = 0x00
LCD_ENTRYSHIFTINCREMENT = 0x01
LCD_ENTRYSHIFTDECREMENT = 0x00

LCD_DISPLAYON  = 0x04
LCD_DISPLAYOFF = 0x00
LCD_CURSORON   = 0x02
LCD_CURSOROFF  = 0x00
LCD_BLINKON    = 0x01
LCD_BLINKOFF   = 0x00

LCD_4BITMODE   = 0x00
LCD_2LINE      = 0x08
LCD_1LINE      = 0x00
LCD_5x8DOTS    = 0x00

# Direcciones de fila en DDRAM (20x4)
LCD_ROW_OFFSETS = (0x00, 0x40, 0x14, 0x54)

# ============================================================
# TASK 2: PINES Y TIEMPOS
# ============================================================
# Asignacion de pines segun contexto:
ENCODER_A = 1   # GPIO 1 -> Canal A del encoder
ENCODER_B = 5   # GPIO 5 -> Canal B del encoder
SELECTOR  = 4   # GPIO 4 -> Pulsador del encoder (activo LOW)

# Tiempos de debounce (en segundos)
DEBOUNCE_ENCODER = 0.005   # 5 ms para encoder (no usado directamente en gpiozero)
DEBOUNCE_SELECTOR = 0.05   # 50 ms para pulsador

# Opciones del menu (5 items)
OPCIONES_MENU = [
    "1. Contador",
    "2. Hora",
    "3. Cronometro",
    "4. Brillo",
    "5. Contraste"
]

VISIBLE_ROWS = 4   # Filas visibles en LCD 20x4
TOTAL_OPTIONS = len(OPCIONES_MENU)  # 5

# Transiciones por detente del encoder EC11
# Estandar: 4 transiciones por detente (15 detentes/vuelta ~30 flances)
# Variante: 2 transiciones por detente (30 detentes/vuelta)
TRANSITIONS_PER_DETENT = 4

# ============================================================
# TASK 2: CLASE LCD I2C PCF8574
# ============================================================

class LCD:
    def __init__(self, bus=1, address=0x27):
        self.addr = address
        self.bus = smbus2.SMBus(bus)
        self.backlight = LCD_BACKLIGHT
        self._init_display()

    def _write4bits(self, value):
        # Escribe 4 bits al expansor + pulso EN
        # Bit 3 = backlight (1=on, 0=off)
        value = value | LCD_BACKLIGHT
        try:
            self.bus.write_byte(self.addr, value)
        except Exception:
            pass

    def _pulse_enable(self, value):
        # Pulso enable: EN alto -> delay -> EN bajo
        value = value | LCD_EN
        try:
            self.bus.write_byte(self.addr, value)
        except Exception:
            pass
        time.sleep(0.0001)
        value = value & ~LCD_EN
        try:
            self.bus.write_byte(self.addr, value)
        except Exception:
            pass
        time.sleep(0.0001)

    def _init_display(self):
        # Secuencia de inicializacion 4-bit
        self._write4bits(0x30)
        time.sleep(0.005)
        self._write4bits(0x30)
        time.sleep(0.0005)
        self._write4bits(0x30)
        time.sleep(0.0001)
        # Function set: 4-bit mode, 2 line, 5x8 dots
        self._write4bits(0x20)
        time.sleep(0.0005)
        # Display on/off control: display on, cursor off, blink off
        self._display_control = LCD_DISPLAYON
        self._send(LCD_DISPLAYCONTROL | self._display_control, 0)
        # Entry mode: increment, no shift
        self._display_mode = LCD_ENTRYLEFT | LCD_ENTRYSHIFTDECREMENT
        self._send(LCD_ENTRYMODESET | self._display_mode, 0)
        # Clear display
        self.clear()
        time.sleep(0.002)

    def clear(self):
        self._send(LCD_CLEARDISPLAY, 0)
        time.sleep(0.002)

    def home(self):
        self._send(LCD_RETURNHOME, 0)
        time.sleep(0.002)

    def set_cursor(self, col, row):
        if row >= 4: row = 3
        self._send(LCD_SETDDRAMADDR | (col + LCD_ROW_OFFSETS[row]), 0)

    def write_string(self, s):
        # Escribe maximo 20 caracteres por fila
        s = s[:20]
        for char in s:
            self._send(ord(char), 1)  # modo = 1 es datos

    def backlight_on(self):
        self.backlight = LCD_BACKLIGHT
        try:
            self.bus.write_byte(self.addr, LCD_BACKLIGHT)
        except Exception:
            pass

    def backlight_off(self):
        self.backlight = LCD_NOBACKLIGHT
        try:
            self.bus.write_byte(self.addr, 0x00)
        except Exception:
            pass

    def close(self):
        try:
            self.bus.close()
        except Exception:
            pass

# ============================================================
# TASK 3: CLASE EncoderDebounced
# ============================================================

class EncoderDebounced:
    def __init__(self, pin_a, pin_b, transitions_per_detent=TRANSITIONS_PER_DETENT):
        self._accum = 0
        self._tpd = transitions_per_detent
        self._rotary = RotaryEncoder(pin_a, pin_b)
        self._event_q = queue.Queue()
        self._rotary.when_rotated_clockwise = self._on_cw
        self._rotary.when_rotated_counter_clockwise = self._on_ccw

    def _on_cw(self):
        self._accum += 1
        if self._accum >= self._tpd:
            self._accum = 0
            self._event_q.put(+1)

    def _on_ccw(self):
        self._accum -= 1
        if self._accum <= -self._tpd:
            self._accum = 0
            self._event_q.put(-1)

    def get_event(self, timeout=0.1):
        """Retorna +1 (CW), -1 (CCW) o 0 si no hay evento"""
        try:
            return self._event_q.get(timeout=timeout)
        except queue.Empty:
            return 0

# ============================================================
# TASK 4: FUNCION draw_menu
# ============================================================

def draw_menu(lcd, options, selected, top_item):
    # Ajustar scroll para mantener selected visible
    if selected < top_item:
        top_item = selected
    if selected >= top_item + VISIBLE_ROWS:
        top_item = selected - VISIBLE_ROWS + 1

    # Construir todas las filas completas (20 chars) antes de escribir
    filas = []
    for row in range(VISIBLE_ROWS):
        idx = top_item + row
        if idx < len(options):
            prefix = "> " if idx == selected else "  "
            line = prefix + options[idx]
            # Rellenar a 20 caracteres
            line = line.ljust(20)[:20]
        else:
            line = " " * 20
        filas.append(line)

    # Escribir cada fila: set_cursor ANTES de write_string
    # LCD row 0 = primera fila visible, row 1 = segunda, etc.
    for row_idx, line in enumerate(filas):
        lcd.set_cursor(0, row_idx)
        lcd.write_string(line)

    return top_item

# ============================================================
# FUNCIONES AUXILIARES
# ============================================================

def leer_encoder(encoder_dev):
    """Retorna +1, -1 o 0 desde la cola del encoder"""
    return encoder_dev.get_event(timeout=0.05)

def leer_selector(selector_dev):
    """Retorna 'CLICK' si fue presionado, None en otro caso"""
    try:
        return selector_dev._event_q.get_nowait()
    except Exception:
        return None

# ============================================================
# TASK 7: MANEJO DE SEÑALES Y LOOP PRINCIPAL
# ============================================================

running = True

def signal_handler(signum, frame):
    global running
    running = False

def main():
    global running

    signal.signal(signal.SIGINT, signal_handler)
    signal.signal(signal.SIGTERM, signal_handler)

    # Inicializar LCD
    lcd = LCD(bus=1, address=0x27)
    lcd.backlight_on()

    # Inicializar encoder con debounce
    encoder = EncoderDebounced(ENCODER_A, ENCODER_B, TRANSITIONS_PER_DETENT)

    # Inicializar selector
    selector = Button(SELECTOR, pull_up=True, bounce_time=DEBOUNCE_SELECTOR)

    # Variables de menu
    selected = 0
    top_item = 0

    # Redraw inicial
    top_item = draw_menu(lcd, OPCIONES_MENU, selected, top_item)

    # Bucle principal - sin bloques largos
    while running:
        # 1. Capturar eventos (non-blocking con timeout)
        ev_encoder = encoder.get_event(timeout=0.05)
        ev_selector = leer_selector(selector)

        # 2. Procesar evento de encoder
        if ev_encoder == +1:  # CW
            selected = min(selected + 1, TOTAL_OPTIONS - 1)
            top_item = draw_menu(lcd, OPCIONES_MENU, selected, top_item)
        elif ev_encoder == -1:  # CCW
            selected = max(selected - 1, 0)
            top_item = draw_menu(lcd, OPCIONES_MENU, selected, top_item)

        # 3. Procesar evento de selector
        if ev_selector == "CLICK":
            # Ejecutar accion del item seleccionado
            accion = selected
            # Resetear contador antes de la accion
            # (puede ser toggle backlight, mostrar submenu, etc.)
            if accion == 3:  # Brillo
                # Alternar backlight
                if lcd.backlight == LCD_BACKLIGHT:
                    lcd.backlight_off()
                else:
                    lcd.backlight_on()
            elif accion == 4:  # Contraste
                # En backpack I2C no se controla contraste; solo info
                pass
            else:
                # Para los items 0-2: solo mostrar info breve
                pass

            # Redibujar menudespues de la accion
            top_item = draw_menu(lcd, OPCIONES_MENU, selected, top_item)

        # Pequeña pausa para estabilidad (nunca > 50ms)
        time.sleep(0.02)

    # Apagado limpio
    lcd.clear()
    try:
        lcd.write_string("Adios!")
    except Exception:
        pass
    time.sleep(1)
    lcd.backlight_off()
    lcd.close()
    encoder._rotary.close()
    selector.close()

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
   sudo apt install python3-smbus2

2. CONEXIONES FISICAS:
   GPIO 1 (Pin 12) -> Canal A (A) del encoder EC11
   GPIO 5 (Pin 29) -> Canal B (B) del encoder EC11
   GPIO 4 (Pin 7)  -> Pulsador (C) del encoder EC11
   GND (Pin 6 u 9) -> Comun (C) del encoder y pulsador

   LCD backpack PCF8574:
   - VCC -> 5V o 3.3V
   - GND -> GND
   - SDA -> GPIO 2 (Pin 3)
   - SCL -> GPIO 3 (Pin 5)
   - A0/A1/A2/A3 -> a GND (para direccion 0x27)

3. FUNCIONAMIENTO EXPECTADO:
   - Al ejecutar, el LCD muestra 4 filas con "> 1. Contador" en fila 0
   - Girar encoder CW/CCW: la flecha se mueve 1 fila por detente (no salta)
   - Vuelta completa (~15 detentes): la flecha se mueve exactamente 15 posiciones
   - En el ultimo item (5. Contraste), girar CW no cambia selected
   - En el primer item (1. Contador), girar CCW no cambia selected
   - Pulsar selector: alterna backlight (solo en item Brillo mostrado)
     o ejecuta accion segun item seleccionado
   - Ctrl+C: cierra limpio, muestra "Adios!" y apaga backlight

4. VALIDACION:
   1. Al ejecutar, el LCD muestra las 4 filas con "> 1. Contador" en fila 0
   2. Girar encoder CW: la flecha baja exactamente 1 fila por detente. No salta 4.
   3. Una vuelta completa mueve la flecha exactamente N posiciones (15 o 30 segun EC11)
   4. En el ultimo item, girar CW no cambia selected (clamp en TOTAL_OPTIONS-1)
   5. En el primer item, girar CCW no cambia selected (clamp en 0)
   6. Tras 100 refrescos, la flecha '>' SIEMPRE esta visible en la fila del item actual
   7. Pulsar selector: ejecuta la accion del item y redibuja el menu
   8. Mantener pulsado mientras se gira: el encoder responde sin saltos
   9. Ctrl+C: cierra limpio, muestra "Adios!" y apaga backlight

5. SOLUCION DE PROBLEMAS:
   - "No se detecta I2C": Verificar conexiones SDA/SCL y direccion 0x27
   - "Display en blanco": Verificar que el backpack PCF8574 tenga poder
   - "No responde": Ejecutar con permisos adecuados
   - "Flecha parpadea": Verificar que no haya lcd.clear() en draw_menu()
   - "Encoder salta items": Verificar TRANSITIONS_PER_DENT = 4 (estandar EC11)

6. EJECUTAR:
   python3 scripts/encoder_script.py
"""