find_package(GTest REQUIRED)
include(GoogleTest)

# Windows searches for the shared library in the folder of the program.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})

# 1. Unit tests of the classes without serial communication. The shared library hides
# internal functions, so these tests contain its object files instead of linking to it.
add_executable(crsf_tests_unit
    samples.cpp
    unit/test_commands.cpp
    unit/test_frame.cpp
    unit/test_messages.cpp
    unit/test_messages_elrs.cpp
    unit/test_parameters.cpp
    $<TARGET_OBJECTS:crsf>
)
target_compile_features(crsf_tests_unit PRIVATE cxx_std_23)
target_compile_definitions(crsf_tests_unit PRIVATE CRSF_BUILDING_LIBRARY)
target_include_directories(crsf_tests_unit PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/src
)
target_link_libraries(crsf_tests_unit PRIVATE GTest::gtest_main)
gtest_discover_tests(crsf_tests_unit TEST_PREFIX Unit. PROPERTIES LABELS unit)

# 2. Tests of the public functions of the shared library
add_executable(crsf_tests_api
    api/test_messages.cpp
    api/test_parameters.cpp
)
target_link_libraries(crsf_tests_api PRIVATE crsf GTest::gtest_main)

if(WIN32)
    # Windows cannot create virtual serial ports without a driver such as com0com.
    set(CRSF_TEST_PORTS "" CACHE STRING
        "Two connected serial ports, e.g. COM10;COM11, required by all tests that communicate")
    if(CRSF_TEST_PORTS)
        list(GET CRSF_TEST_PORTS 0 port_a)
        list(GET CRSF_TEST_PORTS 1 port_b)
        add_compile_definitions(CRSF_TEST_PORT_A="${port_a}" CRSF_TEST_PORT_B="${port_b}")
        set(lock RESOURCE_LOCK serial_ports)
    endif()
endif()
if(NOT WIN32 OR CRSF_TEST_PORTS)
    target_sources(crsf_tests_api PRIVATE
        samples.cpp
        api/test_connection.cpp
        api/test_parameter_client.cpp
        api/test_parameter_server.cpp
    )
    target_include_directories(crsf_tests_api PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

    # 3. Two processes that communicate over a virtual serial line
    add_executable(crsf_tests_communication_launcher
        $<IF:$<BOOL:${WIN32}>,communication/launcher_windows.cpp,communication/launcher_posix.cpp>)
    target_compile_features(crsf_tests_communication_launcher PRIVATE cxx_std_23)
    target_include_directories(crsf_tests_communication_launcher PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

    function(add_communication_test name program_a program_b)
        foreach(program ${program_a} ${program_b})
            add_executable(crsf_tests_communication_${program} communication/${program}.cpp)
            target_include_directories(crsf_tests_communication_${program} PRIVATE
                ${CMAKE_CURRENT_SOURCE_DIR})
            target_link_libraries(crsf_tests_communication_${program} PRIVATE crsf)
        endforeach()
        add_test(NAME Communication.${name} COMMAND
            crsf_tests_communication_launcher
            $<TARGET_FILE:crsf_tests_communication_${program_a}>
            $<TARGET_FILE:crsf_tests_communication_${program_b}>)
        set_tests_properties(Communication.${name} PROPERTIES
            LABELS communication TIMEOUT 60 ${lock})
    endfunction()
    add_communication_test(Messages messages_sender messages_receiver)
    add_communication_test(Parameters parameters_client parameters_server)
    add_communication_test(Commands commands_client commands_server)
    target_sources(crsf_tests_communication_messages_sender PRIVATE samples.cpp)
    target_sources(crsf_tests_communication_messages_receiver PRIVATE samples.cpp)
endif()
gtest_discover_tests(crsf_tests_api TEST_PREFIX Api. PROPERTIES LABELS api ${lock})
