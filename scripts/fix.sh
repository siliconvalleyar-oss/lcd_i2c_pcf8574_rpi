#!/usr/bin/env bash
set -euo pipefail

# ============================================================================
# scripts/fix_st7920.sh
#
# Corrige el bug en setPin() de St7920Display::setPin():
#   El ioctl GPIO_V2_LINE_SET_VALUES_IOCTL usa mask/bits con el INDICE dentro
#   del request (0=CS, 1=CLK, 2=DATA), NO el numero de GPIO (8, 10, 11).
#   El codigo original hacia '1u << 8', '1u << 10', '1u << 11', que el kernel
#   rechaza con EINVAL porque mask excede num_lines=3. Resultado: los pines
#   quedaban congelados en su estado inicial y el ST7920 nunca recibia reloj.
#
# Estructura esperada del repo:
#   Makefile
#   include/st7920display.hpp
#   src/st7920display.cpp
#   scripts/fix_st7920.sh     <-- este script
#
# Uso:
#   scripts/fix_st7920.sh                 # detecta la raiz automaticamente
#   scripts/fix_st7920.sh /ruta/al/repo   # fuerza la raiz
#
# Reversible: los archivos originales se guardan con .bak.TIMESTAMP
# ============================================================================

# --- 1. Localizar la raiz del repo ------------------------------------------
detect_repo_root() {
    # 1) Si se paso argumento, usarlo
    if [[ $# -ge 1 && -n "${1:-}" ]]; then
        (cd "$1" && pwd)
        return
    fi
    # 2) Si el script esta en scripts/ del repo, subir un nivel
    local script_dir
    script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    if [[ -f "$script_dir/../Makefile" && -d "$script_dir/../src" ]]; then
        (cd "$script_dir/.." && pwd)
        return
    fi
    # 3) Si se ejecuta desde la raiz del repo, usar el cwd
    if [[ -f "./Makefile" && -d "./src" && -d "./include" ]]; then
        pwd
        return
    fi
    # 4) Fallar
    echo "ERROR: no encuentro la raiz del proyecto (Makefile + src/ + include/)"
    echo "Uso: $0 [ruta_al_repo]"
    exit 1
}

REPO_ROOT="$(detect_repo_root "${1:-}")"
cd "$REPO_ROOT"

echo "Raiz del proyecto: $REPO_ROOT"

# --- 2. Verificar estructura ------------------------------------------------
CPP="src/st7920display.cpp"
HPP="include/st7920display.hpp"

if [[ ! -f "$CPP" ]]; then
    echo "ERROR: falta $CPP"; exit 1
fi
if [[ ! -f "$HPP" ]]; then
    echo "ERROR: falta $HPP"; exit 1
fi
if [[ ! -f "Makefile" ]]; then
    echo "WARNING: no hay Makefile; no se podra compilar automaticamente"
fi

# --- 3. Backups -------------------------------------------------------------
TS=$(date +%Y%m%d_%H%M%S)
cp "$CPP" "${CPP}.bak.${TS}"
cp "$HPP" "${HPP}.bak.${TS}"
echo "Backups: ${CPP}.bak.${TS}  ${HPP}.bak.${TS}"

# --- 4. Aplicar el parche con Python (verifica todo antes de escribir) ------
python3 - "$CPP" "$HPP" <<'PYEOF'
import sys

cpp_path, hpp_path = sys.argv[1], sys.argv[2]

with open(cpp_path, 'r', encoding='utf-8') as f:
    cpp = f.read()
with open(hpp_path, 'r', encoding='utf-8') as f:
    hpp = f.read()

# --- bloque original de setPin() ---
old_setpin = '''void St7920Display::setPin(unsigned line, bool value) {
    if (gpioFd_ < 0) return;

    struct gpio_v2_line_values values;
    std::memset(&values, 0, sizeof(values));
    values.mask = 1u << line;
    values.bits = value ? (1u << line) : 0u;

    int rc = ::ioctl(gpioFd_, GPIO_V2_LINE_SET_VALUES_IOCTL, &values);
    if (rc < 0) {
        std::cerr << "Warning: setPin(" << line << ") failed: "
                  << strerror(errno) << std::endl;
    }
}'''

new_setpin = '''void St7920Display::setPin(unsigned index, bool value) {
    if (gpioFd_ < 0) return;

    struct gpio_v2_line_values values;
    std::memset(&values, 0, sizeof(values));
    // IMPORTANTE: mask/bits usan el INDICE dentro del request (0=CS, 1=CLK, 2=DATA),
    // NO el numero de GPIO (8, 10, 11). El kernel valida mask contra num_lines.
    values.mask = 1u << index;
    values.bits = value ? (1u << index) : 0u;

    int rc = ::ioctl(gpioFd_, GPIO_V2_LINE_SET_VALUES_IOCTL, &values);
    if (rc < 0) {
        std::cerr << "Warning: setPin(index=" << index << ") failed: "
                  << strerror(errno) << std::endl;
    }
}'''

# --- bloque original de setters ---
old_setters = '''void St7920Display::setCs(bool state) {
    // state=true  -> CS activo (físicamente HIGH si cs_active_low_=false)
    // state=false -> CS inactivo
    bool phys = cs_active_low_ ? !state : state;
    setPin(cs_line_, phys);
}

void St7920Display::setClk(bool state)  { setPin(clk_line_,  state); }
void St7920Display::setData(bool state) { setPin(data_line_, state); }'''

new_setters = '''void St7920Display::setCs(bool state) {
    // state=true -> CS activo. Con cs_active_low_=false, fisicamente HIGH.
    bool phys = cs_active_low_ ? !state : state;
    setPin(0, phys);   // CS = offsets[0] = indice 0
}

void St7920Display::setClk(bool state)  { setPin(1, state); }  // CLK = offsets[1] = indice 1
void St7920Display::setData(bool state) { setPin(2, state); }  // DATA = offsets[2] = indice 2'''

# --- declaracion original en hpp ---
old_decl = '''    // Cambia UN solo pin. No toca los otros dos.
    void setPin(unsigned line, bool value);'''

new_decl = '''    // Cambia UN solo pin. 'index' es el indice dentro del request (0=CS, 1=CLK, 2=DATA),
    // NO el numero de GPIO (8, 10, 11). Requiere que initGpio haya pedido los offsets
    // en el orden exacto CS, CLK, DATA (que es lo que hace).
    void setPin(unsigned index, bool value);'''

# --- pre-verificacion: si algun bloque falta, abortar sin tocar nada ---
errors = []
if old_setpin not in cpp:
    errors.append(f"{cpp_path}: no se encontro el bloque setPin() original")
if old_setters not in cpp:
    errors.append(f"{cpp_path}: no se encontro el bloque de setters original")
if old_decl not in hpp:
    errors.append(f"{hpp_path}: no se encontro la declaracion setPin(unsigned line, ...)")

if errors:
    for e in errors:
        print("ERROR:", e)
    print("No se modifico ningun archivo.")
    sys.exit(2)

# --- aplicar ---
cpp = cpp.replace(old_setpin, new_setpin, 1)
cpp = cpp.replace(old_setters, new_setters, 1)
hpp = hpp.replace(old_decl, new_decl, 1)

with open(cpp_path, 'w', encoding='utf-8') as f:
    f.write(cpp)
with open(hpp_path, 'w', encoding='utf-8') as f:
    f.write(hpp)

print(f"OK: {cpp_path} parcheado")
print(f"OK: {hpp_path} parcheado")
PYEOF

# --- 5. Verificacion post-parche --------------------------------------------
echo
if ! grep -qF 'values.mask = 1u << index;' "$CPP"; then
    echo "ERROR: setPin() NO fue parcheado"; exit 3
fi
if ! grep -qF 'setPin(0, phys)' "$CPP" || \
   ! grep -qF 'setPin(1, state)' "$CPP" || \
   ! grep -qF 'setPin(2, state)' "$CPP"; then
    echo "ERROR: setters NO fueron parcheados"; exit 3
fi
echo "OK: verificacion post-parche"

# --- 6. Compilacion ---------------------------------------------------------
if [[ -f Makefile ]]; then
    echo
    echo "=== make clean ==="
    make clean >/dev/null 2>&1 || true
    echo "=== make ==="
    if make; then
        echo
        echo "=== Compilacion OK ==="
    else
        echo
        echo "ERROR: la compilacion fallo"
        echo "Rollback:"
        echo "  mv ${CPP}.bak.${TS} ${CPP}"
        echo "  mv ${HPP}.bak.${TS} ${HPP}"
        exit 4
    fi
else
    echo
    echo "(No hay Makefile; recompila con tu build system habitual)"
fi

# --- 7. Instrucciones finales -----------------------------------------------
BIN=""
if [[ -f Makefile ]]; then
    # Intentar detectar el nombre del binario desde el Makefile
    BIN=$(grep -oE '^TARGET[[:space:]]*[:?+]?=[[:space:]]*[^[:space:]]+' Makefile 2>/dev/null \
          | head -1 | awk -F'=' '{print $2}' | tr -d ' ' || true)
fi

echo
echo "=== Proximos pasos ==="
echo "  1) Detener cualquier instancia previa del driver:"
echo "       sudo pkill -f '${BIN:-menu}' || true"
echo "  2) Verificar que los GPIO estan libres:"
echo "       gpioinfo | grep -E 'line\\s+(8|10|11):'"
echo "     Los 3 deben decir 'unused' (o 'used by st7920' tras arrancar)."
echo "  3) Ejecutar el binario:"
if [[ -n "$BIN" ]]; then
    echo "       ./$BIN"
else
    echo "       ./<tu_binario>"
fi
echo "  4) Mirar el LCD: deberian aparecer las 4 lineas del menu."
echo
echo "=== Si algo sale mal, rollback completo ==="
echo "  mv ${CPP}.bak.${TS} ${CPP}"
echo "  mv ${HPP}.bak.${TS} ${HPP}"
