cmake_minimum_required(VERSION 3.21)

project(Gpt9803Pilot
    VERSION 1.0.0
    DESCRIPTION "Pilotage du testeur électrique GW Instek GPT-9803"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Qt 6.2 minimum : version fournie par Ubuntu 22.04 (6.4 sur Debian 12 et Ubuntu 24.04).
find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 SerialPort Sql Network)
# D-Bus sert à transmettre le mot de passe Wi-Fi à NetworkManager sans le
# placer dans la ligne de commande. Il est présent sur toute distribution Linux.
find_package(Qt6 6.2 QUIET COMPONENTS DBus)

# qt_standard_project_setup() n'existe qu'à partir de Qt 6.3.
if(COMMAND qt_standard_project_setup)
    qt_standard_project_setup()
else()
    set(CMAKE_AUTOMOC ON)
    include(GNUInstallDirs)
endif()

option(GPT_BUILD_TESTS "Compiler les tests automatisés" ON)
option(GPT_BUILD_SIMULATOR "Compiler le simulateur GPT-9803" ON)

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

if(GPT_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(src)
add_subdirectory(simulator)
add_subdirectory(app)

if(GPT_BUILD_TESTS)
    add_subdirectory(tests)
endif()
