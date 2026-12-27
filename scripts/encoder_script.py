#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Encoder rotativo + selector + menu LCD I2C (Raspberry Pi)
# Encoder/selector: gpiozero. LCD: smbus2 (PCF8574 + HD44780).

from gpiozero import Button, RotaryEncoder
import smbus2
import time
import signal
import queue
import threading

# ============================================================
# CONSTANTES LCD (PCF8574 + HD44780)
# ============================================================
LCD_RS = 0x01
LCD_RW = 0x02
LCD_EN = 0x04
LCD_BACKLIGHT = 0x08

LCD_CLEARDISPLAY   = 0x01
LCD_RETURNHOME     = 0x02
LCD_ENTRYMODESET   = 0x04
LCD_DISPLAYCONTROL = 0x08
LCD_FUNCTIONSET    = 0x20
LCD_SETDDRAMADDR   = 0x80

LCD_ENTRYLEFT           = 0x02
LCD_ENTRYSHIFTDECREMENT = 0x00

LCD_DISPLAYON = 0x04
LCD_CURSOROFF = 0x00
LCD_BLINKOFF  = 0x00

LCD_4BITMODE = 0x00
LCD_2LINE    = 0x08
LCD_5x8DOTS  = 0x00

LCD_ROW_OFFSETS = (0x00, 0x40, 0x14, 0x54)

# ============================================================
# PINES
# ============================================================
ENCODER_A = 5   # canal A (según C++ que funcionó)
ENCODER_B = 1   # canal B
SELECTOR  = 4

# gpiozero emite 1 evento por transición (4 por detente).
# Acumular 4 -> 1 evento por detente.
TRANSITIONS_PER_DETENT = 2

DEBOUNCE_SELECTOR = 0.05

OPCIONES_MENU = [
    "1. Contador",
    "2. Hora",
    "3. Cronometro",
    "4. Brillo",
    "5. Contraste",
]

VISIBLE_ROWS = 4
TOTAL_OPTIONS = len(OPCIONES_MENU)

# ============================================================
# LCD
# ============================================================
class LCD:
    def __init__(self, bus=1, address=0x27):
        self.addr = address
        self.bus = smbus2.SMBus(bus)
        self.backlight = LCD_BACKLIGHT
        self._init_display()

    def _write(self, byte):
        self.bus.write_byte(self.addr, byte | self.backlight)

    def _write4bits(self, value):
        # Pulso EN: high -> low para latch
        # value incluye RS si es dato (ya añadido por _send)
        self._write(value | LCD_EN)
        time.sleep(0.0005)
        self._write(value)
        time.sleep(0.0005)

    def _send(self, value, mode):
        high = (value & 0xF0) | mode
        low  = ((value << 4) & 0xF0) | mode
        self._write4bits(high)
        self._write4bits(low)

    def _cmd(self, c):
        self._send(c, 0)

    def _data(self, d):
        self._send(d, LCD_RS)

    def _init_display(self):
        time.sleep(0.05)
        # Sync 8-bit
        self._write4bits(0x30); time.sleep(0.005)
        self._write4bits(0x30); time.sleep(0.001)
        self._write4bits(0x30); time.sleep(0.001)
        # Switch 4-bit
        self._write4bits(0x20); time.sleep(0.001)
        # Function set: 4-bit, 2-line, 5x8
        self._cmd(LCD_FUNCTIONSET | LCD_4BITMODE | LCD_2LINE | LCD_5x8DOTS)
        time.sleep(0.001)
        # Display on, cursor off, blink off
        self._cmd(LCD_DISPLAYCONTROL | LCD_DISPLAYON | LCD_CURSOROFF | LCD_BLINKOFF)
        time.sleep(0.001)
        # Entry mode
        self._cmd(LCD_ENTRYMODESET | LCD_ENTRYLEFT | LCD_ENTRYSHIFTDECREMENT)
        time.sleep(0.001)
        # Clear
        self._cmd(LCD_CLEARDISPLAY)
        time.sleep(0.002)

    def clear(self):
        self._cmd(LCD_CLEARDISPLAY)
        time.sleep(0.002)

    def set_cursor(self, col, row):
        if row > 3: row = 3
        if col > 19: col = 19
        self._cmd(LCD_SETDDRAMADDR | (col + LCD_ROW_OFFSETS[row]))

    def write_string(self, s):
        for ch in s[:20]:
            self._data(ord(ch))

    def backlight_on(self):
        self.backlight = LCD_BACKLIGHT
        self._write(0)

    def backlight_off(self):
        self.backlight = 0
        self._write(0)

    def close(self):
        try: self.bus.close()
        except: pass

# ============================================================
# ENCODER + SELECTOR
# ============================================================
class EncoderSelector:
    def __init__(self, pin_a, pin_b, pin_sel):
        self._accum = 0
        self._tpd = TRANSITIONS_PER_DETENT
        self._rotary = RotaryEncoder(pin_a, pin_b)
        self._button = Button(pin_sel, pull_up=True, bounce_time=DEBOUNCE_SELECTOR)
        self.events = queue.Queue()

        self._rotary.when_rotated_clockwise = self._on_cw
        self._rotary.when_rotated_counter_clockwise = self._on_ccw
        self._button.when_pressed = self._on_click

    def _on_cw(self):
        self._accum += 1
        if self._accum >= self._tpd:
            self._accum = 0
            self.events.put(("ENC", +1))

    def _on_ccw(self):
        self._accum -= 1
        if self._accum <= -self._tpd:
            self._accum = 0
            self.events.put(("ENC", -1))

    def _on_click(self):
        self.events.put(("SEL", None))

    def get(self, timeout=0.1):
        try:
            return self.events.get(timeout=timeout)
        except queue.Empty:
            return (None, None)

    def close(self):
        try: self._rotary.close()
        except: pass
        try: self._button.close()
        except: pass

# ============================================================
# MENU
# ============================================================
def draw_menu(lcd, options, selected, top_item):
    if selected < top_item:
        top_item = selected
    if selected >= top_item + VISIBLE_ROWS:
        top_item = selected - VISIBLE_ROWS + 1

    for row in range(VISIBLE_ROWS):
        idx = top_item + row
        if idx < len(options):
            prefix = "> " if idx == selected else "  "
            line = prefix + options[idx]
        else:
            line = ""
        line = line.ljust(20)[:20]
        lcd.set_cursor(0, row)
        lcd.write_string(line)
    return top_item

# ============================================================
# MAIN
# ============================================================
running = True
def _sig(sig, frame):
    global running
    running = False

def main():
    global running
    signal.signal(signal.SIGINT, _sig)
    signal.signal(signal.SIGTERM, _sig)

    lcd = LCD(bus=1, address=0x27)
    lcd.backlight_on()

    enc = EncoderSelector(ENCODER_A, ENCODER_B, SELECTOR)

    selected = 0
    top_item = 0
    top_item = draw_menu(lcd, OPCIONES_MENU, selected, top_item)

    while running:
        kind, val = enc.get(timeout=0.1)
        if kind == "ENC":
            if val > 0:
                selected = min(selected + 1, TOTAL_OPTIONS - 1)
            else:
                selected = max(selected - 1, 0)
            top_item = draw_menu(lcd, OPCIONES_MENU, selected, top_item)
        elif kind == "SEL":
            # Acción simple: mostrar opción seleccionada
            lcd.clear()
            lcd.set_cursor(0, 0)
            lcd.write_string(OPCIONES_MENU[selected][:20])
            lcd.set_cursor(0, 3)
            lcd.write_string("Click para volver")
            # Esperar otro click
            while running:
                k, _ = enc.get(timeout=0.1)
                if k == "SEL":
                    break
            top_item = draw_menu(lcd, OPCIONES_MENU, selected, top_item)

    lcd.clear()
    lcd.set_cursor(0, 0)
    lcd.write_string("Adios!")
    time.sleep(0.5)
    lcd.backlight_off()
    lcd.close()
    enc.close()

if __name__ == "__main__":
    main()
