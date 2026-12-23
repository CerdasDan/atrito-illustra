# Atrito Illustra: as ferramentas próprias (quadros, balões, réguas, retículas, linhas de ação…)
set(kritatoolatrito_SOURCES
    AtritoToolPlugin.cpp
    AtritoFerramenta.cpp
    )

kis_add_library(kritatoolatrito MODULE ${kritatoolatrito_SOURCES})
target_link_libraries(kritatoolatrito PRIVATE kritaui)
install(TARGETS kritatoolatrito DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
