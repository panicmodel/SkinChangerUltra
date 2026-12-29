#include <oliviauth.h>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    oliviauth::set_runtime_directory(argv[1]);
    oliviauth::set_error_display(oliviauth::ErrorDisplay::Silent);
    const bool initialized = oliviauth::init("1.0.0", oliviauth::Mode::Socket);
    std::cout << "initialized=" << initialized << " error_code="
              << static_cast<int>(oliviauth::last_error_code()) << std::endl;
    if (initialized) oliviauth::close();
    return initialized ? 0 : 1;
}
