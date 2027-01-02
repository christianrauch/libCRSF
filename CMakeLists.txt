cmake_minimum_required(VERSION 4.2)
project(libCRSF LANGUAGES CXX)

option(BUILD_TESTING "Build the tests" OFF)
option(CRSF_BUILD_EXAMPLES "Build the examples" ON)
option(CRSF_SANITISE "Find memory errors and undefined behaviour at runtime (GCC and Clang)" OFF)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

if(WIN32)
    # The asio.pc of vcpkg lacks the include directory.
    find_path(ASIO_INCLUDE_DIRS asio.hpp REQUIRED)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(ASIO REQUIRED asio)
endif()

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Wconversion)
endif()
if(CRSF_SANITISE)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()
if(LINUX AND NOT CRSF_SANITISE)
    # Report undefined symbols when linking the library, as macOS and Windows always do.
    # Clang does not link the sanitisers to shared libraries, only to programs.
    add_link_options(LINKER:--no-undefined)
endif()
if(WIN32)
    add_compile_definitions(_WIN32_WINNT=0x0A00) # Windows 10 or newer
endif()

add_library(crsf SHARED
    src/address.cpp
    src/commands.cpp
    src/connection.cpp
    src/error.cpp
    src/frame.cpp
    src/messages.cpp
    src/parameter_client.cpp
    src/parameter_server.cpp
    src/parameters.cpp
    src/serial_port.cpp
)
target_compile_features(crsf PUBLIC cxx_std_23)
target_include_directories(crsf PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_include_directories(crsf SYSTEM PRIVATE ${ASIO_INCLUDE_DIRS})
target_compile_definitions(crsf PRIVATE CRSF_BUILDING_LIBRARY)
set_target_properties(crsf PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

if(CRSF_BUILD_EXAMPLES)
    # Simple examples for each part of the library
    add_executable(crsf_command_receive examples/api/crsf_command_receive.cpp)
    target_link_libraries(crsf_command_receive PRIVATE crsf)

    add_executable(crsf_command_send examples/api/crsf_command_send.cpp)
    target_link_libraries(crsf_command_send PRIVATE crsf)

    add_executable(crsf_message_receive examples/api/crsf_message_receive.cpp)
    target_link_libraries(crsf_message_receive PRIVATE crsf)

    add_executable(crsf_message_send examples/api/crsf_message_send.cpp)
    target_link_libraries(crsf_message_send PRIVATE crsf)

    add_executable(crsf_msp_request examples/api/crsf_msp_request.cpp)
    target_link_libraries(crsf_msp_request PRIVATE crsf)

    add_executable(crsf_parameter_client examples/api/crsf_parameter_client.cpp)
    target_link_libraries(crsf_parameter_client PRIVATE crsf)

    add_executable(crsf_parameter_server examples/api/crsf_parameter_server.cpp)
    target_link_libraries(crsf_parameter_server PRIVATE crsf)

    # Programs for a real receiver
    add_executable(crsf_messages_read examples/crsf_messages_read.cpp)
    target_link_libraries(crsf_messages_read PRIVATE crsf)

    add_executable(crsf_parameters_list examples/crsf_parameters_list.cpp)
    target_link_libraries(crsf_parameters_list PRIVATE crsf)

    install(TARGETS crsf_command_receive crsf_command_send crsf_message_receive
                    crsf_message_send crsf_messages_read crsf_msp_request
                    crsf_parameter_client crsf_parameter_server crsf_parameters_list)
endif()

if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()

install(TARGETS crsf EXPORT libCRSFTargets)
install(DIRECTORY include/crsf DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES package.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/libcrsf)
install(EXPORT libCRSFTargets NAMESPACE crsf::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libCRSF
)
configure_package_config_file(cmake/libCRSFConfig.cmake.in libCRSFConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libCRSF
)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/libCRSFConfig.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libCRSF
)
