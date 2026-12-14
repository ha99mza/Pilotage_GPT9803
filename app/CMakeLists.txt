qt_add_executable(gpt9803-pilot main.cpp)

set(QML_SOURCES
    qml/Main.qml
    qml/Theme.qml
    qml/StatusPill.qml
    qml/TouchButton.qml
    qml/VoltageChart.qml
    qml/StepTable.qml
    qml/TestPage.qml
    qml/HistoryPage.qml
    qml/SettingsPage.qml
    qml/TesterSettings.qml
    qml/ProgramSettings.qml
    qml/CloudSettings.qml
    qml/WifiSettings.qml
    qml/Card.qml
    qml/AppTextField.qml
    qml/AppCheckBox.qml
    qml/SegmentedControl.qml
    qml/FormRow.qml
    qml/Icon.qml
    qml/MetricTile.qml
    qml/ScrollPage.qml
)

# Les fichiers QML sont servis à plat sous qrc:/qt/qml/Gpt9803/.
foreach(f ${QML_SOURCES})
    get_filename_component(name ${f} NAME)
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()

qt_add_qml_module(gpt9803-pilot
    URI Gpt9803
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    QML_FILES ${QML_SOURCES}
)

target_link_libraries(gpt9803-pilot PRIVATE
    gpt_core gpt_sim
    Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)

install(TARGETS gpt9803-pilot RUNTIME DESTINATION bin)

target_compile_definitions(gpt9803-pilot PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}")

if(GPT_BUILD_TESTS)
    # Chargement de l'interface sans écran : aucune erreur QML tolérée.
    add_test(NAME qml_smoke
             COMMAND gpt9803-pilot --smoke-test --simulator
                     --config ${CMAKE_CURRENT_BINARY_DIR}/smoke/settings.ini
                     --db ${CMAKE_CURRENT_BINARY_DIR}/smoke/smoke.sqlite)
    set_tests_properties(qml_smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
