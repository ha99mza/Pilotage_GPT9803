# Bibliothèque métier : aucune dépendance à QML, testable de bout en bout.
add_library(gpt_core STATIC
    core/Types.h                core/Types.cpp
    protocol/GptProtocol.h      protocol/GptProtocol.cpp
    serial/Transport.h
    serial/SerialTransport.h    serial/SerialTransport.cpp
    serial/PortCatalog.h        serial/PortCatalog.cpp
    serial/ScpiChannel.h        serial/ScpiChannel.cpp
    device/TesterLink.h         device/TesterLink.cpp
    test/VerdictEvaluator.h     test/VerdictEvaluator.cpp
    test/TestController.h       test/TestController.cpp
    storage/Database.h          storage/Database.cpp
    cloud/RecordSerializer.h    cloud/RecordSerializer.cpp
    cloud/CloudClient.h         cloud/CloudClient.cpp
    cloud/SyncManager.h         cloud/SyncManager.cpp
    settings/AppSettings.h      settings/AppSettings.cpp
    wifi/NmcliParser.h          wifi/NmcliParser.cpp
    wifi/WifiManager.h          wifi/WifiManager.cpp
    ui/ConnectionController.h   ui/ConnectionController.cpp
    ui/HistoryModel.h           ui/HistoryModel.cpp
)

target_include_directories(gpt_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(gpt_core PUBLIC
    Qt6::Core Qt6::SerialPort Qt6::Sql Qt6::Network)

if(TARGET Qt6::DBus)
    target_link_libraries(gpt_core PUBLIC Qt6::DBus)
    target_compile_definitions(gpt_core PUBLIC GPT_HAVE_DBUS=1)
endif()
