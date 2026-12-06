file(GLOB THEME_FONTS ${CMAKE_CURRENT_LIST_DIR}/../../ui/fonts/font_instr_*.c)
set(PROJECT_SRCS
    main.c debug.c
    ../../ui/face.c ../../ui/imu.c ../../ui/pip.c ../../ui/doodle.c
    ../../ui/pet.c ../../ui/shell.c ../../ui/apps.c ../../ui/voice.c
    ../../ui/theme.c ../../ui/mic.c)
idf_component_register(SRCS ${PROJECT_SRCS} ${THEME_FONTS}
                       INCLUDE_DIRS ../../ui)
set_source_files_properties(${PROJECT_SRCS} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
# the face renderers: per-pixel loops in IRAM (FACE_HOT); no errno from the little libm still called
set_source_files_properties(../../ui/face.c PROPERTIES COMPILE_OPTIONS "-fno-math-errno;-fno-trapping-math;-O3;-Wall;-Wextra"
                            COMPILE_DEFINITIONS "FACE_HOT=__attribute__((section(\".iram1.face\")))")
