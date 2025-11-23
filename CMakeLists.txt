# DHT11 Library
add_library(dht11 INTERFACE)

target_sources(dht11 INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}/dht11.c
)

target_include_directories(dht11 INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}
)

target_link_libraries(dht11 INTERFACE
    pico_stdlib
    hardware_gpio
)

