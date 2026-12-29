#include <oliviauth.h>
#include <xor.h>

#include <iostream>
#include <string>

static void wait_for_enter() {
    std::cout << RXorScoped("\nPress Enter to exit...").get() << std::flush;
    std::string ignored;
    std::getline(std::cin, ignored);
}

static int fail_with_error(const char* step, bool close_auth = false) {
    std::cerr << RXorScoped("\nOliviaAuth ").get() << step << RXorScoped(" failed.\n").get();
    const std::string report = oliviauth::diagnostic_report();
    if (!report.empty()) {
        std::cerr << report;
    } else if (!oliviauth::last_error().empty()) {
        std::cerr << oliviauth::last_error() << RXorScoped("\n").get();
    }
    if (close_auth) {
        oliviauth::close();
    }
    wait_for_enter();
    return 1;
}

static void run_app() {
    auto* session = oliviauth::session();
    if (!session) return;

    auto app_vars = oliviauth::get_all_app_vars();
    auto welcome = oliviauth::get_app_var(RXorScoped("welcome_message").get());

    std::cout << RXorScoped("\nAuthentication OK\n").get();
    std::cout << RXorScoped("User: ").get() << session->username() << RXorScoped("\n").get();
    std::cout << RXorScoped("Subscription active: ").get()
              << (session->has_subscription() ? RXorScoped("yes").get() : RXorScoped("no").get())
              << RXorScoped("\n").get();
    std::cout << RXorScoped("Time left: ").get() << session->subscription_time_left() << RXorScoped("\n").get();
    std::cout << RXorScoped("App vars loaded: ").get() << app_vars.size() << RXorScoped("\n").get();
    if (!welcome.is_null()) {
        std::cout << RXorScoped("Message: ").get() << welcome.as_string() << RXorScoped("\n").get();
    }

    // Any other .cpp can include <oliviauth.h> and use the same authenticated DLL state:
    // auto value = oliviauth::get_app_var(RXorScoped("config").get());
}

int main() {
    oliviauth::install_crash_handler();
    oliviauth::set_error_display(oliviauth::ErrorDisplay::Silent);

    if (!oliviauth::init(RXorScoped("1.0.0").get(), oliviauth::Mode::Socket)) {
        return fail_with_error(RXorScoped("init").get());
    }

    std::string license_key;
    std::cout << RXorScoped("License key: ").get();
    std::getline(std::cin, license_key);

    if (!oliviauth::license(license_key)) {
        return fail_with_error(RXorScoped("license").get(), true);
    }

    if (!oliviauth::has_subscription()) {
        std::cerr << RXorScoped("No active subscription.\n").get();
        oliviauth::close();
        wait_for_enter();
        return 1;
    }

    run_app();

    oliviauth::close();
    wait_for_enter();
    return 0;
}
