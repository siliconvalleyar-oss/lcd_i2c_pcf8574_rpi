#!/usr/bin/env python3
"""
Test ST7920 (LCD 128x64) en modo SERIE.

Conexión física:
    GPIO 8  -> LCD pin 4 (RS/CS)
    GPIO 11 -> LCD pin 6 (EN/SCLK)
    GPIO 10 -> LCD pin 5 (RW/SID)
    PSB del módulo -> GND   (¡obligatorio para modo serie!)

Uso:
    python3 st7920.py                      # config por defecto: CS activo ALTO, 100 kHz
    python3 st7920.py --cs-active-low      # CS activo BAJO (algunos módulos RepRap)
    python3 st7920.py --slow               # T_HALF = 20 µs (~25 kHz), más lento
    python3 st7920.py --init-graphic       # incluye 0x34/0x36 (extended/graphic mode)
    python3 st7920.py --sweep              # barre CS-HIGH y CS-LOW automáticamente
"""
import argparse
import sys
import time

try:
    import gpiod
    from gpiod.line import Direction, Value
except ImportError:
    print("ERROR: falta gpiod v2. Instalar con 'pip install gpiod'")
    sys.exit(1)

# ---------------------------------------------------------------------------
# Configuración de pines (BCM)
# ---------------------------------------------------------------------------
CHIP       = "/dev/gpiochip0"
CS_GPIO    = 8
CLK_GPIO   = 11
DATA_GPIO  = 10

# Velocidades: T_HALF es la duración de cada semiciclo de SCLK.
#   5 µs  -> SCLK nominal ~100 kHz (por defecto, seguro)
#  10 µs  -> ~50 kHz
#  20 µs  -> ~25 kHz (--slow)
T_HALF_DEFAULT = 5e-6
T_HALF_SLOW    = 20e-6

# Direcciones DDRAM del ST7920 en modo texto (4 filas × 16 columnas)
DDRAM_BASE = (0x80, 0x90, 0x88, 0x98)


# ---------------------------------------------------------------------------
# Driver
# ---------------------------------------------------------------------------
class ST7920:
    def __init__(self, req, cs_gpio, clk_gpio, data_gpio,
                 cs_active_low, t_half):
        self.req       = req
        self.cs_gpio   = cs_gpio
        self.clk_gpio  = clk_gpio
        self.data_gpio = data_gpio
        self.cs_low    = cs_active_low
        self.t_half    = t_half

    # --- primitivas GPIO ---------------------------------------------------
    def _cs(self, active: bool):
        if self.cs_low:
            v = Value.INACTIVE if active else Value.ACTIVE
        else:
            v = Value.ACTIVE if active else Value.INACTIVE
        self.req.set_value(self.cs_gpio, v)

    def _clk(self, v: bool):
        self.req.set_value(self.clk_gpio,
                           Value.ACTIVE if v else Value.INACTIVE)

    def _data(self, v: bool):
        self.req.set_value(self.data_gpio,
                           Value.ACTIVE if v else Value.INACTIVE)

    # --- bit-bang SPI ------------------------------------------------------
    def _send_byte(self, b: int):
        for i in range(7, -1, -1):
            self._data((b >> i) & 1)
            time.sleep(self.t_half)
            self._clk(True)
            time.sleep(self.t_half)
            self._clk(False)
            time.sleep(self.t_half)

    def _send_frame(self, sync: int, payload: int):
        # CS activo
        self._cs(True)
        time.sleep(self.t_half)
        self._send_byte(sync)                     # 0xF8 = cmd, 0xFA = data
        self._send_byte(payload & 0xF0)           # nibble alto
        self._send_byte((payload << 4) & 0xF0)    # nibble bajo
        time.sleep(self.t_half)
        self._cs(False)
        time.sleep(80e-6)                         # >= 72 µs entre ops

    def cmd(self, c: int):
        self._send_frame(0xF8, c)

    def data(self, d: int):
        self._send_frame(0xFA, d)

    # --- API de alto nivel -------------------------------------------------
    def init(self, extended: bool = False):
        time.sleep(0.05)                # power-on > 40 ms
        self.cmd(0x30); time.sleep(0.010)   # wake-up x3
        self.cmd(0x30); time.sleep(0.0001)
        self.cmd(0x30); time.sleep(0.0001)

        if extended:
            # Salir de modo texto, activar modo gráfico (algunos módulos lo piden)
            self.cmd(0x34); time.sleep(0.0001)   # extended instruction set
            self.cmd(0x36); time.sleep(0.0001)   # graphic display ON

        self.cmd(0x0C); time.sleep(0.0001)   # display ON, cursor OFF
        self.cmd(0x01); time.sleep(0.002)    # clear (>= 1.6 ms)
        self.cmd(0x06); time.sleep(0.0001)   # entry mode: inc, no shift

    def clear(self):
        self.cmd(0x01)
        time.sleep(0.002)

    def set_cursor(self, col: int, row: int):
        row &= 3
        col &= 0x0F
        self.cmd(DDRAM_BASE[row] | col)

    def write_str(self, s: str):
        for ch in s:
            self.data(ord(ch) & 0xFF)


# ---------------------------------------------------------------------------
# Reserva de líneas
# ---------------------------------------------------------------------------
def request_gpio():
    cfg = {
        CS_GPIO:   gpiod.LineSettings(direction=Direction.OUTPUT,
                                      output_value=Value.INACTIVE),
        CLK_GPIO:  gpiod.LineSettings(direction=Direction.OUTPUT,
                                      output_value=Value.INACTIVE),
        DATA_GPIO: gpiod.LineSettings(direction=Direction.OUTPUT,
                                      output_value=Value.INACTIVE),
    }
    try:
        return gpiod.request_lines(CHIP, consumer="st7920-test", config=cfg)
    except Exception as e:
        print(f"ERROR reservando GPIOs: {e}")
        print("Causa probable: SPI0 reclamando GPIO 8 (CS0). Soluciones:")
        print("  a) añadir 'dtoverlay=spi0-0cs' a /boot/firmware/config.txt y reboot")
        print("  b) o deshabilitar SPI0: 'dtparam=spi=off' y reboot")
        print("  c) o mover CS a otro GPIO libre y editar CS_GPIO en este script")
        print("Verificar con:  gpioinfo | grep -E 'line\\s+(8|10|11):'")
        sys.exit(1)


# ---------------------------------------------------------------------------
# Rutina de prueba para una configuración concreta
# ---------------------------------------------------------------------------
def run_test(req, cs_active_low: bool, t_half: float, extended_init: bool):
    lcd = ST7920(req, CS_GPIO, CLK_GPIO, DATA_GPIO,
                 cs_active_low=cs_active_low, t_half=t_half)

    cs_str = "LOW" if cs_active_low else "HIGH"
    print()
    print("=" * 60)
    print(f"  CS activo {cs_str:4s} | T_HALF = {t_half*1e6:.1f} µs "
          f"(SCLK ~{1/(2*t_half)/1000:.0f} kHz) | init extended = {extended_init}")
    print("=" * 60)

    lcd.init(extended=extended_init)

    lcd.set_cursor(0, 0); lcd.write_str("Hola ST7920!")
    lcd.set_cursor(0, 1); lcd.write_str("Linea 2 OK")
    lcd.set_cursor(0, 2); lcd.write_str("Linea 3 OK")
    lcd.set_cursor(0, 3); lcd.write_str("Linea 4 OK")

    print("  -> texto enviado. Mirar el LCD ahora.")


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser(description="Test ST7920 serie")
    ap.add_argument("--cs-active-low", action="store_true",
                    help="CS activo BAJO (por defecto: activo ALTO, según datasheet)")
    ap.add_argument("--slow", action="store_true",
                    help="SCLK ~25 kHz (T_HALF = 20 µs)")
    ap.add_argument("--init-graphic", action="store_true",
                    help="incluye 0x34/0x36 (extended/graphic mode)")
    ap.add_argument("--sweep", action="store_true",
                    help="prueba las 4 combinaciones (CS LOW/HIGH × init normal/graphic)")
    ap.add_argument("--hold", type=float, default=5.0,
                    help="segundos que mantiene el texto en pantalla por prueba (def: 5)")
    args = ap.parse_args()

    t_half = T_HALF_SLOW if args.slow else T_HALF_DEFAULT

    req = request_gpio()
    with req:
        if args.sweep:
            # Prueba las 4 combinaciones. Entre cada una, forzamos un reset
            # (power-cycle lógico): enviamos 0x30 y limpiamos.
            combos = [
                (False, False),   # CS activo HIGH, init normal
                (True,  False),   # CS activo LOW,  init normal
                (False, True),    # CS activo HIGH, init extended
                (True,  True),    # CS activo LOW,  init extended
            ]
            print("MODO SWEEP: se probarán 4 combinaciones. "
                  "Mirá el LCD en cada paso y anotá en cuál aparece el texto.")
            for cs_low, ext in combos:
                run_test(req, cs_low, t_half, ext)
                for _ in range(int(args.hold)):
                    time.sleep(1)
        else:
            run_test(req, args.cs_active_low, t_half, args.init_graphic)
            print(f"\nManteniendo {args.hold:.0f} s. Ctrl+C para salir.")
            try:
                time.sleep(args.hold)
            except KeyboardInterrupt:
                pass
            print("\nBye")


if __name__ == "__main__":
    main()
