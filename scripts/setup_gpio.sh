#!/bin/bash
# Script para configurar GPIO 1, 12 y 22 como entrada con pull-up
# Ejecutar como root: sudo ./setup_gpio.sh

# Colores para output
RED='\033[0;31m'
GREEN='\033[0;32m'
NC='\033[0m' # No Color

echo "=== Configurando GPIO para encoder rotativo 1V3 ==="
echo ""

# Verificar si estamos en Raspberry Pi
if command -v raspi-gpio &>/dev/null; then
    echo "Herramienta raspi-gpio encontrada, configurando pines..."
    
    # Configurar GPIO 1
    raspi-gpio set 1 ip
    raspi-gpio set 1 dh
    
    # Configurar GPIO 12
    raspi-gpio set 12 ip
    raspi-gpio set 12 dh
    
    # Configurar GPIO 22
    raspi-gpio set 22 ip
    raspi-gpio set 22 dh
    
    echo -e "${GREEN}GPIO configurados exitosamente con raspi-gpio${NC}"
else
    echo -e "${RED}Advertencia: raspi-gpio no encontrado${NC}"
    echo "Este script está diseñado para Raspberry Pi OS."
    echo "Intenta configurar los pull-ups manualmente con:"
    echo "  sudo raspi-gpio set 1 ip"
    echo "  sudo raspi-gpio set 1 dh"
    echo "  sudo raspi-gpio set 12 ip"
    echo "  sudo raspi-gpio set 12 dh"
    echo "  sudo raspi-gpio set 22 ip"
    echo "  sudo raspi-gpio set 22 dh"
fi

echo ""
echo "=== Verificación manual recomendada ==="
echo "Ejecuta: raspi-gpio get 1"
echo "Ejecuta: raspi-gpio get 12"
echo "Ejecuta: raspi-gpio get 22"
echo ""

echo "Ya puede ejecutar './lcd_test' para probar el menú."
