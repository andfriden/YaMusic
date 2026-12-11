# Проверка QML линтером. Ошибки и обращения к несуществующим свойствам
# валят тест: именно так был пропущен `playlistCard.cardMenu`, который
# компилировался, но падал с TypeError при первом клике.
if(NOT QMLLINT)
    message(FATAL_ERROR "qmllint не найден")
endif()

file(GLOB_RECURSE QML_FILES "${SOURCE_DIR}/qml/*.qml")
list(APPEND QML_FILES "${SOURCE_DIR}/Main.qml")

# Уровень "error" у --missing-property появился только в Qt 6.10: в 6.9
# допустимы disable/info/warning, и CLI падает с usage на "error".
execute_process(
        COMMAND "${QMLLINT}" --version
        OUTPUT_VARIABLE QMLLINT_VERSION_OUTPUT
        ERROR_QUIET
)

set(QMLLINT_MISSING_LEVEL "error")

if(QMLLINT_VERSION_OUTPUT MATCHES "6\\.([0-9]+)"
        AND CMAKE_MATCH_1 AND CMAKE_MATCH_1 LESS 10)
    set(QMLLINT_MISSING_LEVEL "warning")
endif()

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
            --missing-property "${QMLLINT_MISSING_LEVEL}"
            --unqualified info
            "${QML_FILE}"
            RESULT_VARIABLE QMLLINT_RESULT
            OUTPUT_VARIABLE QMLLINT_OUTPUT
            ERROR_VARIABLE QMLLINT_ERRORS
    )

    set(QMLLINT_FILE_PROBLEMS "${QMLLINT_OUTPUT}${QMLLINT_ERRORS}")

    # В 6.9 warning по категории не даёт ненулевой код, поэтому наличие
    # обращений к несуществующим свойствам ловим по тексту сообщения.
    if(QMLLINT_MISSING_LEVEL STREQUAL "warning"
            AND QMLLINT_FILE_PROBLEMS MATCHES "\\[missing-property\\]")
        set(QMLLINT_RESULT 1)
    endif()

    if(NOT QMLLINT_RESULT EQUAL 0)
        string(APPEND QMLLINT_PROBLEMS "${QMLLINT_FILE_PROBLEMS}\n")
    endif()

    math(EXPR QMLLINT_COUNT "${QMLLINT_COUNT} + 1")
endforeach()

if(QMLLINT_PROBLEMS)
    message(FATAL_ERROR "qmllint нашёл проблемы:\n${QMLLINT_PROBLEMS}")
endif()

message(STATUS "qmllint: ${QMLLINT_COUNT} файлов без ошибок")