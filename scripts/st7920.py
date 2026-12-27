#!/usr/bin/env python3
"""
Test mínimo ST7920 (LCD 128x64) en modo SERIE.
- Chip: /dev/gpiochip0
- CS   = GPIO 9   -> LCD pin 4 (RS/CS)
- CLK  = GPIO 11  -> LCD pin 6 (EN/SCLK)
- DATA = GPIO 10  -> LCD pin 5 (RW/SID)
Requisito HW: PSB del módulo a GND (modo serie).
"""
import time
import sys

try:
    import gpiod
    from gpiod.line import Direction, Value
except ImportError:
    print("ERROR: falta gpiod v2. Instalar con 'sudo apt install python3-gpiod'")
    sys.exit(1)

CHIP      = "/dev/gpiochip0"
CS_GPIO   = 9
CLK_GPIO  = 11
DATA_GPIO = 10

# 1 µs por semiciclo = 500 kHz SCLK (el ST7920 tolera hasta ~1 MHz)
T_HALF = 1e-6


def main():
    cfg = {
        CS_GPIO:   gpiod.LineSettings(direction=Direction.OUTPUT, output_value=Value.ACTIVE),    # CS inactivo (1)
        CLK_GPIO:  gpiod.LineSettings(direction=Direction.OUTPUT, output_value=Value.INACTIVE),  # CLK 0
        DATA_GPIO: gpiod.LineSettings(direction=Direction.OUTPUT, output_value=Value.INACTIVE),  # DATA 0
    }

    try:
        req = gpiod.request_lines(CHIP, consumer="st7920-test", config=cfg)
    except Exception as e:
        print(f"ERROR reservando GPIOs: {e}")
        print("Probable causa: SPI0 habilitado reclamando GPIO 9/10/11,")
        print("o los pines no existen en este chip. Revisar con 'gpioinfo'.")
        sys.exit(1)

    with req:
        def cs(v):   req.set_value(CS_GPIO,   Value.ACTIVE if v else Value.INACTIVE)
        def clk(v):  req.set_value(CLK_GPIO,  Value.ACTIVE if v else Value.INACTIVE)
        def data(v): req.set_value(DATA_GPIO, Value.ACTIVE if v else Value.INACTIVE)

        # --- Bit-bang SPI: MSB primero, CLK idle bajo ---
        def send_byte(b):
            for i in range(7, -1, -1):
                data((b >> i) & 1)
                time.sleep(T_HALF)
                clk(True)
                time.sleep(T_HALF)
                clk(False)
                time.sleep(T_HALF)

        # --- Protocolo ST7920 serie: 3 bytes por operación ---
        def send_cmd(cmd):
            cs(False)
            send_byte(0xF8)                 # sync + write + RS=0 (comando)
            send_byte(cmd & 0xF0)
            send_byte((cmd << 4) & 0xF0)
            cs(True)
            time.sleep(72e-6)               # >= 72 µs entre instrucciones

        def send_data(d):
            cs(False)
            send_byte(0xFA)                 # sync + write + RS=1 (dato)
            send_byte(d & 0xF0)
            send_byte((d << 4) & 0xF0)
            cs(True)
            time.sleep(72e-6)

        # --- Secuencia de init (modo serie) ---
        def init_display():
            time.sleep(0.05)                # >40 ms power-on
            send_cmd(0x30); time.sleep(0.010)   # wake-up x3
            send_cmd(0x30); time.sleep(0.0001)
            send_cmd(0x30); time.sleep(0.0001)
            send_cmd(0x0C); time.sleep(0.0001)  # display ON, cursor OFF
            send_cmd(0x01); time.sleep(0.002)   # clear (>=1.6 ms)
            send_cmd(0x06); time.sleep(0.0001)  # entry mode inc/dec

        # --- Direcciones DDRAM (SOLO 16 columnas visibles en modo texto) ---
        BASE = (0x80, 0x90, 0x88, 0x98)

        def set_cursor(col, row):
            row = row & 3
            col = col & 0x0F                # clamp a 16 columnas
            send_cmd(BASE[row] | col)

        def write_str(s):
            for c in s:
                send_data(ord(c) & 0xFF)

        print("Iniciando ST7920 ...")
        init_display()

        set_cursor(0, 0); write_str("Hola ST7920!")     # 12 chars
        set_cursor(0, 1); write_str("Linea 2 OK")       # 10 chars
        set_cursor(0, 2); write_str("Linea 3 OK")
        set_cursor(0, 3); write_str("Linea 4 OK")

        print("Listo. Deberías ver 4 líneas en el LCD.")
        print("Si NO se ve nada:")
        print("  1) Confirmar PSB a GND en el módulo")
        print("  2) Confirmar cableado: GPIO9->LCD pin4, GPIO11->pin6, GPIO10->pin5")
        print("  3) Confirmar que SPI0 está deshabilitado (ls /dev/spidev*)")
        print("  4) Medir con osciloscopio/logic analyzer CLK en GPIO11 durante el arranque")
        print("Ctrl+C para salir.")

        try:
            while True:
                time.sleep(1)
        except KeyboardInterrupt:
            print("\nBye")


if __name__ == "__main__":
    main()
