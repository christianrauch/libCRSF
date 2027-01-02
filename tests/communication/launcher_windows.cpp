// Runs two programs, which communicate over two connected serial ports:
//
//   crsf_tests_communication_launcher <program A> <program B>
#include "virtual_serial_line.hpp"

#include <windows.h>

#include <array>
#include <cstdlib>
#include <iostream>
#include <string>

int
main(int argc, char **argv)
{
    if (argc != 3)
    {
        std::cerr << "usage: crsf_tests_communication_launcher <program A> <program B>"
                  << std::endl;
        return EXIT_FAILURE;
    }

    const VirtualSerialLine line;
    std::array<HANDLE, 2> processes{};
    bool success = true;
    for (std::size_t i = 0; i < 2; ++i)
    {
        std::string command = "\"" + std::string(argv[1 + i]) + "\" " + line.devices[i];
        STARTUPINFOA startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!::CreateProcessA(nullptr, command.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr,
                              &startup, &process))
        {
            std::cerr << "CreateProcess failed: " << ::GetLastError() << std::endl;
            success = false;
            break;
        }
        ::CloseHandle(process.hThread);
        processes[i] = process.hProcess;
    }

    const ULONGLONG deadline = ::GetTickCount64() + 45'000;
    for (std::size_t i = 0; i < 2; ++i)
    {
        if (!processes[i])
        {
            continue;
        }
        const ULONGLONG now = ::GetTickCount64();
        const DWORD wait = success && now < deadline ? static_cast<DWORD>(deadline - now) : 0;
        DWORD status = EXIT_FAILURE;
        if (::WaitForSingleObject(processes[i], wait) != WAIT_OBJECT_0)
        {
            ::TerminateProcess(processes[i], EXIT_FAILURE);
        }
        else
        {
            ::GetExitCodeProcess(processes[i], &status);
        }
        if (status != EXIT_SUCCESS)
        {
            std::cerr << "process '" << argv[1 + i] << "' failed or timed out" << std::endl;
            success = false;
        }
        ::CloseHandle(processes[i]);
    }
    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
