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
ENCODER_A = 1
ENCODER_B = 5
SELECTOR  = 4
DEBOUNCE_ENCODER = 0.005
DEBOUNCE_SELECTOR = 0.05

OPCIONES_MENU = [
    "1. Contador",
    "2. Hora",
    "3. Cronometro",
    "4. Brillo",
    "5. Contraste"
]

VISIBLE_ROWS = 4
TOTAL_OPTIONS = len(OPCIONES_MENU)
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
        # Debug: confirm LCD response
        try:
            self._write4bits(0x30)
            time.sleep(0.01)
            print("DEBUG: LCD init sequence step 1 OK", flush=True)
        except Exception as e:
            print(f"DEBUG: LCD init step 1 failed: {e}", flush=True)

    def _write4bits(self, value):
        value = value | LCD_BACKLIGHT
        try:
            self.bus.write_byte(self.addr, value)
        except Exception as e:
            print(f"DEBUG: _write4bits error: {e}", flush=True)
        # No hardware here, so we just log

    def _pulse_enable(self, value):
        value = value | LCD_EN
        try:
            self.bus.write_byte(self.addr, value)
        except Exception as e:
            print(f"DEBUG: _pulse_enable error: {e}", flush=True)
        time.sleep(0.0001)
        value = value & ~LCD_EN
        try:
            self.bus.write_byte(self.addr, value)
        except Exception as e:
            print(f"DEBUG: _pulse_enable end error: {e}", flush=True)

    def _send(self, value, mode):
        high_nibble = value & 0xF0
        low_nibble = (value & 0x0F) << 4
        self._write4bits(high_nibble | mode)
        time.sleep(0.0001)
        self._write4bits(low_nibble | mode)
        time.sleep(0.0001)

    def _init_display(self):
        # Secuencia de inicializacion 4-bit paso a paso con debug
        try:
            self._write4bits(0x30)
            time.sleep(0.005)
            print("DEBUG: LCD init step 1 (0x30) OK", flush=True)
        except Exception as e:
            print(f"DEBUG: LCD init step 1 failed: {e}", flush=True)

        try:
            self._write4bits(0x30)
            time.sleep(0.0005)
            print("DEBUG: LCD init step 2 (0x30) OK", flush=True)
        except Exception as e:
            print(f"DEBUG: LCD init step 2 failed: {e}", flush=True)

        try:
            self._write4bits(0x30)
            time.sleep(0.0001)
            print("DEBUG: LCD init step 3 (0x30) OK", flush=True)
        except Exception as e:
            print(f"DEBUG: LCD init step 3 failed: {e}", flush=True)

        try:
            self._write4bits(0x20)
            time.sleep(0.0005)
            print("DEBUG: LCD init step 4 (0x20) OK", flush=True)
        except Exception as e:
            print(f"DEBUG: LCD init step 4 failed: {e}", flush=True)

        # Display on/off control: display on, cursor off, blink off
        self._display_control = LCD_DISPLAYON
        try:
            self._send(LCD_DISPLAYCONTROL | self._display_control, 0)
            print("DEBUG: LCD display control OK", flush=True)
        except Exception as e:
            print(f"DEBUG: LCD display control failed: {e}", flush=True)

        # Entry mode: increment, no shift
        self._display_mode = LCD_ENTRYLEFT | LCD_ENTRYSHIFTDECREMENT
        try:
            self._send(LCD_ENTRYMODESET | self._display_mode, 0)
            print("DEBUG: LCD entry mode OK", flush=True)
        except Exception as e:
            print(f"DEBUG: LCD entry mode failed: {e}", flush=True)

        # Clear display
        try:
            self.clear()
            time.sleep(0.002)
            print("DEBUG: LCD clear OK", flush=True)
        except Exception as e:
            print(f"DEBUG: LCD clear failed: {e}", flush=True)

    def _write4bits(self, value):
        value = value | LCD_BACKLIGHT
        try:
            self.bus.write_byte(self.addr, value)
        except Exception as e:
            print(f"DEBUG: _write4bits error: {e}", flush=True)
        # No hardware here, so we just log

    def _pulse_enable(self, value):
        value = value | LCD_EN
        try:
            self.bus.write_byte(self.addr, value)
        except Exception as e:
            print(f"DEBUG: _pulse_enable error: {e}", flush=True)
        time.sleep(0.0001)
        value = value & ~LCD_EN
        try:
            self.bus.write_byte(self.addr, value)
        except Exception as e:
            print(f"DEBUG: _pulse_enable end error: {e}", flush=True)

    def _send(self, value, mode):
        high_nibble = value & 0xF0
        low_nibble = (value & 0x0F) << 4
        self._write4bits(high_nibble | mode)
        time.sleep(0.0001)
        self._write4bits(low_nibble | mode)
        time.sleep(0.0001)

    def clear(self):
        try:
            self._send(LCD_CLEARDISPLAY, 0)
            time.sleep(0.002)
        except Exception as e:
            print(f"DEBUG: clear error: {e}", flush=True)

    def home(self):
        try:
            self._send(LCD_RETURNHOME, 0)
            time.sleep(0.002)
        except Exception as e:
            print(f"DEBUG: home error: {e}", flush=True)

    def set_cursor(self, col, row):
        if row >= 4: row = 3
        try:
            self._send(LCD_SETDDRAMADDR | (col + LCD_ROW_OFFSETS[row]), 0)
        except Exception as e:
            print(f"DEBUG: set_cursor error: {e}", flush=True)

    def write_string(self, s):
        s = s[:20]
        for char in s:
            try:
                self._send(ord(char), 1)
            except Exception as e:
                print(f"DEBUG: write_string error: {e}", flush=True)

    def backlight_on(self):
        self.backlight = LCD_BACKLIGHT
        try:
            self.bus.write_byte(self.addr, LCD_BACKLIGHT)
        except Exception as e:
            print(f"DEBUG: backlight_on error: {e}", flush=True)

    def backlight_off(self):
        self.backlight = LCD_NOBACKLIGHT
        try:
            self.bus.write_byte(self.addr, 0x00)
        except Exception as e:
            print(f"DEBUG: backlight_off error: {e}", flush=True)

    def close(self):
        try:
            self.bus.close()
        except Exception as e:
            print(f"DEBUG: close error: {e}", flush=True)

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
        try:
            return self._event_q.get(timeout=timeout)
        except queue.Empty:
            return 0

# ============================================================
# TASK 4: FUNCION draw_menu
# ============================================================

def draw_menu(lcd, options, selected, top_item):
    if selected < top_item:
        top_item = selected
    if selected >= top_item + VISIBLE_ROWS:
        top_item = selected - VISIBLE_ROWS + 1
    filas = []
    for row in range(VISIBLE_ROWS):
        idx = top_item + row
        if idx < len(options):
            prefix = "> " if idx == selected else "  "
            line = prefix + options[idx]
            line = line.ljust(20)[:20]
        else:
            line = " " * 20
        filas.append(line)
    for row_idx, line in enumerate(filas):
        # Debug: print what would be sent to LCD
        print(f"DEBUG: LCD row {row_idx}: '{line}'", flush=True)
        lcd.set_cursor(0, row_idx)
        lcd.write_string(line)
    return top_item

# ============================================================
# TASK 5: FUNCION main
# ============================================================

running = True
def signal_handler(signum, frame):
    global running
    running = False

def main():
    global running
    signal.signal(signal.SIGINT, signal_handler)
    signal.signal(signal.SIGTERM, signal_handler)
    
    # Debug init
    print("DEBUG: Starting main()", flush=True)
    print("DEBUG: Initializing LCD...", flush=True)
    lcd = LCD(bus=1, address=0x27)
    lcd.backlight_on()
    print("DEBUG: LCD initialized, backlight on", flush=True)
    
    encoder = EncoderDebounced(ENCODER_A, ENCODER_B, TRANSITIONS_PER_DETENT)
    selector = Button(SELECTOR, pull_up=True, bounce_time=DEBOUNCE_SELECTOR)
    selected = 0
    top_item = 0
    top_item = draw_menu(lcd, OPCIONES_MENU, selected, top_item)
    print("DEBUG: Initial menu drawn", flush=True)
    
    while running:
        ev_encoder = encoder.get_event(timeout=0.05)
        if ev_encoder == +1:
            selected = min(selected + 1, TOTAL_OPTIONS - 1)
            top_item = draw_menu(lcd, OPCIONES_MENU, selected, top_item)
            print(f"DEBUG: Encoder CW, selected={selected}", flush=True)
        elif ev_encoder == -1:
            selected = max(selected - 1, 0)
            top_item = draw_menu(lcd, OPCIONES_MENU, selected, top_item)
            print(f"DEBUG: Encoder CCW, selected={selected}", flush=True)
        time.sleep(0.02)
    
    print("DEBUG: Shutting down...", flush=True)
    lcd.clear()
    try:
        lcd.write_string("Adios!")
    except Exception as e:
        print(f"DEBUG: shutdown write error: {e}", flush=True)
    time.sleep(1)
    lcd.backlight_off()
    lcd.close()
    encoder._rotary.close()
    selector.close()
    print("DEBUG: Shutdown complete", flush=True)

if __name__ == "__main__":
    main()