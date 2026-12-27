#!/usr/bin/env python3
"""
Test mínimo ST7920 (LCD 128x64) en modo SERIE.
- Chip: /dev/gpiochip0
- CS   = GPIO 8   -> LCD pin 4 (RS/CS)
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
    print("ERROR: falta gpiod v2. Instalar con 'pip install gpiod'")
    sys.exit(1)

CHIP      = "/dev/gpiochip0"
CS_GPIO   = 8
CLK_GPIO  = 11
DATA_GPIO = 10

# Tiempo por semiciclo. 5 µs -> SCLK ~100 kHz nominal (muy seguro en Python)
# Si aún no funciona, probar 10e-6 o 20e-6.
T_HALF = 5e-6

# Polaridad de CS:
#   True  -> CS activo BAJO (LOW durante transferencia) -- común en RepRap
#   False -> CS activo ALTO (HIGH durante transferencia) -- datasheet ST7920
# Si con True no se ve nada, cambiar a False y reintentar.
CS_ACTIVE_LOW = True


def main():
    cfg = {
        CS_GPIO:   gpiod.LineSettings(direction=Direction.OUTPUT, output_value=Value.INACTIVE),
        CLK_GPIO:  gpiod.LineSettings(direction=Direction.OUTPUT, output_value=Value.INACTIVE),
        DATA_GPIO: gpiod.LineSettings(direction=Direction.OUTPUT, output_value=Value.INACTIVE),
    }

    try:
        req = gpiod.request_lines(CHIP, consumer="st7920-test", config=cfg)
    except Exception as e:
        print(f"ERROR reservando GPIOs: {e}")
        print("Causa probable: SPI0 habilitado reclamando GPIO 10/11.")
        print("  ls /dev/spidev*                         (no debe listar nada)")
        print("  gpioinfo | grep -E 'line\\s+(8|10|11):'")
        sys.exit(1)

    with req:
        def cs(active):
            if CS_ACTIVE_LOW:
                v = Value.INACTIVE if active else Value.ACTIVE
            else:
                v = Value.ACTIVE if active else Value.INACTIVE
            req.set_value(CS_GPIO, v)

        def clk(v):
            req.set_value(CLK_GPIO, Value.ACTIVE if v else Value.INACTIVE)

        def data(v):
            req.set_value(DATA_GPIO, Value.ACTIVE if v else Value.INACTIVE)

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
        #   byte 0 = sync (0xF8 cmd / 0xFA data)
        #   byte 1 = nibble alto del byte útil (bits 7..4)
        #   byte 2 = nibble bajo del byte útil (bits 7..4)
        def send_cmd(cmd):
            cs(True)
            time.sleep(T_HALF)
            send_byte(0xF8)
            send_byte(cmd & 0xF0)
            send_byte((cmd << 4) & 0xF0)
            time.sleep(T_HALF)
            cs(False)
            time.sleep(80e-6)                # >= 72 µs entre instrucciones

        def send_data(d):
            cs(True)
            time.sleep(T_HALF)
            send_byte(0xFA)
            send_byte(d & 0xF0)
            send_byte((d << 4) & 0xF0)
            time.sleep(T_HALF)
            cs(False)
            time.sleep(80e-6)

        # --- Secuencia de init (modo serie) ---
        def init_display():
            time.sleep(0.05)                       # >40 ms power-on
            send_cmd(0x30); time.sleep(0.010)      # wake-up x3
            send_cmd(0x30); time.sleep(0.0001)
            send_cmd(0x30); time.sleep(0.0001)
            send_cmd(0x0C); time.sleep(0.0001)     # display ON
            send_cmd(0x01); time.sleep(0.002)      # clear (>= 1.6 ms)
            send_cmd(0x06); time.sleep(0.0001)     # entry mode

        # --- Direcciones DDRAM (16 columnas visibles) ---
        BASE = (0x80, 0x90, 0x88, 0x98)

        def set_cursor(col, row):
            row = row & 3
            col = col & 0x0F
            send_cmd(BASE[row] | col)

        def write_str(s):
            for c in s:
                send_data(ord(c) & 0xFF)

        print(f"ST7920 test: CS=GPIO{CS_GPIO} "
              f"({'active LOW' if CS_ACTIVE_LOW else 'active HIGH'}), "
              f"CLK=GPIO{CLK_GPIO}, DATA=GPIO{DATA_GPIO}")
        print(f"T_HALF={T_HALF*1e6:.1f} us -> SCLK nominal ~{1/(2*T_HALF)/1000:.0f} kHz")
        print("Iniciando ST7920 ...")

        init_display()

        set_cursor(0, 0); write_str("Hola ST7920!")
        set_cursor(0, 1); write_str("Linea 2 OK")
        set_cursor(0, 2); write_str("Linea 3 OK")
        set_cursor(0, 3); write_str("Linea 4 OK")

        print("Listo. Deberías ver 4 líneas en el LCD.")
        print()
        print("Si NO se ve nada:")
        print("  1) Confirmar PSB del módulo a GND (modo serie)")
        print("  2) Confirmar cableado:")
        print("       GPIO8  -> LCD pin 4 (RS/CS)")
        print("       GPIO11 -> LCD pin 6 (EN/SCLK)")
        print("       GPIO10 -> LCD pin 5 (RW/SID)")
        print("  3) Confirmar que SPI0 está deshabilitado:")
        print("       ls /dev/spidev*   -> no debe listar nada")
        print("  4) Confirmar que los pines están reclamados por el script:")
        print("       gpioinfo | grep -E 'line\\s+(8|10|11):'")
        print("       Debe decir 'used by \"st7920-test\"'")
        print("  5) Si sigue sin verse, cambiar CS_ACTIVE_LOW = False y reintentar")
        print("     (el datasheet del ST7920 indica CS activo ALTO en modo serie)")
        print("  6) Si tampoco, subir T_HALF a 10e-6 o 20e-6")
        print("Ctrl+C para salir.")

        try:
            while True:
                time.sleep(1)
        except KeyboardInterrupt:
            print("\nBye")


if __name__ == "__main__":
    main()
