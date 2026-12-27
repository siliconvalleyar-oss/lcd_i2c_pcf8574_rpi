cmake_minimum_required(VERSION 3.14)
project(encoder_rotativo CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Opciones de biblioteca
# Opcion 1: pigpio (recomendado para Raspberry Pi)
# find_package(pigpio REQUIRED)
# target_link_libraries(encoder_rotativo pigpio)

# Opcion 2: libgpiod (alternativa moderna)
# find_package(KF5LibGit2 REQUIRED) # no, esta no es la correcta
# target_link_libraries(encoder_rotativo gpiod)

# Opcion 3: Sin libreria externa - usar lecturas directas de /dev/gpiochip0
# O en este caso, el codigo usa polling simualdo para demostracion

# Nombre del ejecutable
set(EXECUTABLE_NAME encoder_rotativo)

# Fuentes del proyecto
set(SOURCES
    src/main.cpp
    # src/encoder.cpp (si fuera necesario)
)

# Headers (solo para referencia, no se compilan directamente en C++)
set(HEADERS
    include/encoder.hpp
    include/event_queue.hpp
)

# Agregar ejecutable
add_executable(${EXECUTABLE_NAME} ${SOURCES} ${HEADERS})

target_include_directories(${EXECUTABLE_NAME} PUBLIC
    ${CMAKE_SOURCE_DIR}/include
)

# Opcional: bandera de optimizacion
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -Wall -Wextra")

# Mensaje de configuracion
message(STATUS "Compilando encoder_rotativo con C++17")
message(STATUS "Fuentes: ${SOURCES}")
message(STATUS "Para usar pigpio: target_link_libraries(encoder_rotativo pigpio)")