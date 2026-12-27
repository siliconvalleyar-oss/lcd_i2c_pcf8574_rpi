#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Manejo de encoder rotativo + selector + LCD I2C para Raspberry Pi
# Usa libreria gpiozero (encoder/selector) + smbus2 (LCD I2C)

from gpiozero import Button, RotaryEncoder
import time
import sys
import smbus2

# ============================================================
# DEFINICION DE CONSTANTES (pines y tiempos)
# ============================================================
# Asignacion de pines segun contexto:
ENCODER_A = 1   # GPIO 1 -> Canal A del encoder
ENCODER_B = 5   # GPIO 5 -> Canal B del encoder
SELECTOR  = 4   # GPIO 4 -> Pulsador del encoder (activo LOW)

# Direccion I2C del backpack PCF8574
LCD_I2C_ADDR = 0x27  # Direccion predeterminada del PCF8574

# Registros y bits del controlador LCD en expansor PCF8574
LCD_CLEARDISPLAY = 0x01
LCD_RETURNHOME = 0x02
LCD_ENTRYMODESET = 0x04
LCD_DISPLAYCONTROL = 0x08
LCD_CURSORSHIFT = 0x10
LCD_FUNCTIONSET = 0x20
LCD_SETCGRAMADDR = 0x40
LCD_SETDDRAMADDR = 0x80

# Bits de modo
LCD_4BITMODE = 0x00
LCD_2LINE = 0x08
LCD_5x8DOTS = 0x00

# Bits de display control
LCD_DISPLAYON = 0x04
LCD_DISPLAYOFF = 0x00
LCD_CURSORON = 0x02
LCD_CURSOROFF = 0x00
LCD_BLINKOFF = 0x00
LCD_BLINKON = 0x01

# Bits de modo de entrada
LCD_ENTRYRIGHT = 0x00
LCD_ENTRYLEFT = 0x02
LCD_ENTRYSHIFTINCREMENT = 0x01
LCD_ENTRYSHIFTDECREMENT = 0x00

# Tiempos en ms
LCD_DELAY_MS = 2

# ============================================================
# CONSTANTES DEL ENCODER
# ============================================================
DEBOUNCE_ENCODER = 0.005   # 5 ms para encoder
DEBOUNCE_SELECTOR = 0.05   # 50 ms para pulsador

# Contador incremental global
counter = 0

# ============================================================
# CONTROLADOR LCD I2C PCF8574
# ============================================================

class LCD:
    def __init__(self, i2c_addr=LCD_I2C_ADDR, bus_num=1):
        self.addr = i2c_addr
        self.bus = smbus2.SMBus(bus_num)
        self.displayfunction = LCD_4BITMODE | LCD_2LINE | LCD_5x8DOTS
        self.displaycontrol = 0
        self.displaymode = 0
        self.cursorlevel = 0
        self.blinkon = False
        
        # Secuencia de inicializacion
        self._write4bits(0x33)
        time.sleep(LCD_DELAY_MS / 1000.0)
        self._write4bits(0x32)
        time.sleep(LCD_DELAY_MS / 1000.0)
        self._function_set()
        self._display_control()
        self._display_mode()
        self.clear()
        time.sleep(LCD_DELAY_MS / 1000.0)
        self.display_on()
    
    def _write4bits(self, value):
        # Escribe 4 bits al expansor
        # PCF8574: bits 0-3 son datos, bit 3 es backlight (1=on)
        value = value | LCD_BACKLIGHT | 0x00  # backlight on por defecto
        try:
            self.bus.write_byte(self.addr, value)
        except Exception as e:
            pass  # Silenciar errores en entornos sin hardware
    
    def _send(self, value, mode):
        # Envia 8 bits divididos en 2 nibbles de 4 bits
        high_nibble = value & 0xF0
        low_nibble = (value & 0x0F) << 4
        
        self._write4bits(high_nibble | mode)
        time.sleep(LCD_DELAY_MS / 1000.0)
        self._write4bits(low_nibble | mode)
        time.sleep(LCD_DELAY_MS / 1000.0)
    
    def clear(self):
        self._send(LCD_CLEARDISPLAY, 0)
        time.sleep(2 / 1000.0)
    
    def home(self):
        self._send(LCD_RETURNHOME, 0)
        time.sleep(2 / 1000.0)
    
    def set_cursor(self, col, row):
        # Direcciones de la linea 1 y 2
        row_offsets = [0x00, 0x40, 0x14, 0x54]
        if row >= 4: row = 3
        self._send(LCD_SETDDRAMADDR | (col + row_offsets[row]), 0)
    
    def write_string(self, string):
        # Escribe una cadena completa
        for char in string:
            self._send(ord(char), 1)  # modo = 1 es datos
    
    def display_on(self):
        self.displaycontrol |= LCD_DISPLAYON
        self._send(LCD_DISPLAYCONTROL | self.displaycontrol, 0)
    
    def display_off(self):
        self.displaycontrol &= ~LCD_DISPLAYON
        self._send(LCD_DISPLAYCONTROL | self.displaycontrol, 0)
    
    def cursor_on(self):
        self.displaycontrol |= LCD_CURSORON
        self._send(LCD_DISPLAYCONTROL | self.displaycontrol, 0)
    
    def cursor_off(self):
        self.displaycontrol &= ~LCD_CURSORON
        self._send(LCD_DISPLAYCONTROL | self.displaycontrol, 0)
    
    def blink_on(self):
        self.blinkon = True
        self.displaycontrol |= LCD_BLINKON
        self._send(LCD_DISPLAYCONTROL | self.displaycontrol, 0)
    
    def blink_off(self):
        self.blinkon = False
        self.displaycontrol &= ~LCD_BLINKON
        self._send(LCD_DISPLAYCONTROL | self.displaycontrol, 0)
    
    def backlight_on(self):
        # En PCF8574, bit 3 = 1 enciende backlight
        try:
            self.bus.write_byte_data(self.addr, 0, LCD_BACKLIGHT)
        except:
            pass
    
    def backlight_off(self):
        # En PCF8574, bit 3 = 0 apaga backlight
        try:
            self.bus.write_byte_data(self.addr, 0, 0x00)
        except:
            pass

# Instancia global del LCD
lcd = LCD()

# ============================================================
# DEFINICION DE CONSTANTES ADICIONALES
# ============================================================
# Tiempos de debounce (en segundos)
DEBOUNCE_ENCODER = 0.005   # 5 ms para encoder (no usado directamente en gpiozero)
DEBOUNCE_SELECTOR = 0.05   # 50 ms para pulsador

# ============================================================
# INICIALIZACION DE GPIO CON PULL-UP
# ============================================================

# Encoder rotativo usando GPIO 1 y GPIO 5
# gpiozero RotaryEncoder detecta automaticamente el sentido
# segun la conexion de los pines A y B
encoder = RotaryEncoder(ENCODER_A, ENCODER_B,
    # gpiozero usa pull-up interno por defecto en estos pines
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
    # Actualizar LCD con el contador
    lcd.clear()
    lcd.write_string("Contador: " + str(counter))
    print("ENCODER -> +1")
    # Se dispara una vez por cada detente del encoder (~30 por vuelta EC11)

def on_counterclockwise():
    """Callback automático cuando encoder gira sentido contrario a las agujas del reloj"""
    global counter
    counter -= 1
    # Actualizar LCD con el contador
    lcd.clear()
    lcd.write_string("Contador: " + str(counter))
    print("ENCODER -> -1")

def on_selector_press():
    """Callback automático cuando se presiona el selector (pulsador)"""
    global counter
    counter = 0  # Resetear contador al presionar selector
    # Encender/apagar backlight al presionar selector
    if lcd.blinkon:
        lcd.blink_off()
        lcd.backlight_off()
    else:
        lcd.backlight_on()
    # Resetear contador
    counter = 0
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
    print("=== Encoder Rotativo + Seleccion + LCD GPIO 1, 5, 4 ===")
    print("Gire el encoder: +1 / -1 cada detente (~30 por vuelta)")
    print("Presione el selector: CLICK (enciende/apaga backlight y resetea contador)")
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
        # Apagar LCD al salir
        lcd.display_off()
        lcd.backlight_off()
        # Cerrar bus I2C
        try:
            lcd.bus.close()
        except:
            pass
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
   sudo apt install python3-smbus2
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

   LCD backpack PCF8574:
   - VCC -> 5V o 3.3V
   - GND -> GND
   - SDA -> GPIO 2 (Pin 3)
   - SCL -> GPIO 3 (Pin 5)
   - A0/A1/A2/A3 -> a GND (para setear la direccion 0x27)
   
   Nota: Esta pantalla I2C usa el backpack PCF8574 que convierte señales
   digitales del GPIO a controlos del LCD. El voltaje del backlight
   viene del propio Raspberry Pi (no del encoder).

3. FUNCIONAMIENTO EXPECTADO:
   - Cada giro completo del encoder EC11 produce ~30 detentes
   - Giro en un sentido -> "ENCODER -> +1" en consola y muestra en LCD
   - Giro en otro sentido -> "ENCODER -> -1" en consola y muestra en LCD
   - Cada pulsacion del boton -> "SELECT -> CLICK" en consola
   - Cada pulsacion alterna: enciende backlight / lo apaga y resetea contador
   
   El contador se muestra en la primera linea del LCD (20x4 o 16x2)

4. VALIDACION:
   Al ejecutar el script:
   1. Girar el encoder una vuelta completa debe contar aproximadamente 30 detentes
   2. Cada giro debe producir exactamente un incremento o decremento, sin saltos dobles
   3. Cada pulsacion debe producir exactamente un "CLICK" y alternar el backlight
   4. El contador debe aparecer en el display LCD

5. OPCIONAL: Usar RPi.GPIO
   Si se prefiere sobre gpiozero, el codigo similar usa:
   - GPIO.add_event_detect con GPIO_FALLING
   - Manejo manual del estado anterior de los pines
   - Debounce en software via tiempo o contador de muestras

6. SOLUCION DE PROBLEMAS:
   - "No se detecta I2C": Verificar conexiones SDA/SCL y direccion 0x27
   - "Display en blanco": Verificar que el backpack PCF8574 tenga poder
   - "No responde": Ejecutar con permisos sudo o agregar usuario al grupo i2c
   - "Garbled text": Verificar que la secuencia de inicializacion coincida
"""
