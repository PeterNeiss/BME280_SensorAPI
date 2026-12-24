# The compensation with libq beside the driver's three others, on simulated sensors. GCC 16.
cmake_minimum_required(VERSION 3.30)
project(bme280_libq C CXX)

include(FetchContent)
FetchContent_Declare(
    libq
    GIT_REPOSITORY https://github.com/PeterNeiss/libq.git
    GIT_TAG 1513688cd4bc4d7bb6728429c0be9448b6e73d08 # after 0.15.0
)
FetchContent_MakeAvailable(libq)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(root ${CMAKE_CURRENT_SOURCE_DIR}/..)
add_executable(simulate simulate.c ${root}/bme280_compensate.cpp)
target_include_directories(simulate PRIVATE ${root})
target_link_libraries(simulate PRIVATE libq::libq)
# The driver once per variant, its public functions renamed.
foreach(variant LIBQ 64BIT 32BIT DOUBLE)
    add_library(driver_${variant} OBJECT ${root}/bme280.c)
    set(names)
    foreach(function init set_regs get_regs set_sensor_settings get_sensor_settings set_sensor_mode get_sensor_mode
                     soft_reset get_sensor_data cal_meas_delay)
        list(APPEND names bme280_${function}=${function}_${variant})
    endforeach()
    target_compile_definitions(driver_${variant} PRIVATE BME280_${variant}_ENABLE ${names}
        bme280_compensate_data=compensate_${variant})
    target_link_libraries(simulate PRIVATE driver_${variant})
endforeach()

enable_testing()
add_test(NAME compensation COMMAND sh -c "$<TARGET_FILE:simulate> | ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/check.py")
