// Runs two programs, which communicate over a virtual serial line:
//
//   crsf_tests_communication_launcher <program A> <program B>
#include "virtual_serial_line.hpp"

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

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
    std::array<pid_t, 2> processes{};
    for (std::size_t i = 0; i < 2; ++i)
    {
        processes[i] = ::fork();
        if (processes[i] == 0)
        {
            ::execl(argv[1 + i], argv[1 + i], line.devices[i].c_str(), nullptr);
            ::_exit(127);
        }
    }

    bool success = true;
    const std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(45);
    for (std::size_t i = 0; i < 2; ++i)
    {
        int status = EXIT_FAILURE;
        while (processes[i] > 0 && ::waitpid(processes[i], &status, WNOHANG) == 0)
        {
            if (!success || std::chrono::steady_clock::now() > deadline)
            {
                ::kill(processes[i], SIGKILL);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (status != 0)
        {
            std::cerr << "process '" << argv[1 + i] << "' failed or timed out" << std::endl;
            success = false;
        }
    }
    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
