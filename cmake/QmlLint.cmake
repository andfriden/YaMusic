# Проверка QML линтером. Ошибки и обращения к несуществующим свойствам
# валят тест: именно так был пропущен `playlistCard.cardMenu`, который
# компилировался, но падал с TypeError при первом клике.
if(NOT QMLLINT)
    message(FATAL_ERROR "qmllint не найден")
endif()

file(GLOB_RECURSE QML_FILES "${SOURCE_DIR}/qml/*.qml")
list(APPEND QML_FILES "${SOURCE_DIR}/Main.qml")

set(QMLLINT_PROBLEMS "")
set(QMLLINT_COUNT 0)

# По файлу за раз: общий вызов на десятки файлов qmllint склеивает вывод
# в нечитаемое сообщение, а так видно конкретный файл и строку.
foreach(QML_FILE IN LISTS QML_FILES)
    execute_process(
            COMMAND
            "${QMLLINT}"
            -I "${QT_QML_DIR}"
            -I "${BUILD_DIR}"
            -I "${SOURCE_DIR}/qml"
            --missing-property error
            --unqualified info
            "${QML_FILE}"
            RESULT_VARIABLE QMLLINT_RESULT
            OUTPUT_VARIABLE QMLLINT_OUTPUT
            ERROR_VARIABLE QMLLINT_ERRORS
    )

    if(NOT QMLLINT_RESULT EQUAL 0)
        string(APPEND QMLLINT_PROBLEMS "${QMLLINT_OUTPUT}${QMLLINT_ERRORS}\n")
    endif()

    math(EXPR QMLLINT_COUNT "${QMLLINT_COUNT} + 1")
endforeach()

if(QMLLINT_PROBLEMS)
    message(FATAL_ERROR "qmllint нашёл проблемы:\n${QMLLINT_PROBLEMS}")
endif()

message(STATUS "qmllint: ${QMLLINT_COUNT} файлов без ошибок")
