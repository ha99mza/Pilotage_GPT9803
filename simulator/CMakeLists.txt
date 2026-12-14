# Cœur du simulateur, réutilisé par les tests automatisés.
add_library(gpt_sim STATIC
    SimDevice.h SimDevice.cpp
    SimTransport.h SimTransport.cpp)
target_include_directories(gpt_sim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gpt_sim PUBLIC gpt_core Qt6::Core)

if(GPT_BUILD_SIMULATOR)
    # Exécutable autonome : pseudo-terminal Linux (--pty) ou vrai port série
    # (--serial, par exemple un adaptateur USB–RS-232 relié en null-modem).
    qt_add_executable(gpt9803-sim main.cpp)
    target_link_libraries(gpt9803-sim PRIVATE gpt_sim Qt6::SerialPort)
    install(TARGETS gpt9803-sim RUNTIME DESTINATION bin)
endif()
