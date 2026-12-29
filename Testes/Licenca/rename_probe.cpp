#include "executable_name.h"
#include <oliviauth.h>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const auto result = skinchanger::rotate_executable_name();
    if (result.error) {
        std::cerr << "rename_error=" << result.error << std::endl;
        return 1;
    }
    oliviauth::set_runtime_directory(argv[1]);
    oliviauth::set_error_display(oliviauth::ErrorDisplay::Silent);
    const bool initialized = oliviauth::init("1.0.0", oliviauth::Mode::Socket);
    std::cout << std::filesystem::path(result.path).string() << std::endl;
    std::cout << "initialized=" << initialized << std::endl;
    if (initialized) oliviauth::close();
    return initialized ? 0 : 1;
}
