#include "license_client.h"
#include "oliviauth.h"
#include <cassert>
#include <iostream>
#include <thread>

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
void settle(skinchanger::LicenseClient& client, Clock::time_point now) {
    const auto deadline = Clock::now() + 4s;
    while (client.busy() && Clock::now() < deadline) {
        client.poll(now);
        std::this_thread::sleep_for(1ms);
    }
    assert(!client.busy());
}
void reset() {
    oliviauth::init_ok = true;
    oliviauth::subscribed = true;
    oliviauth::heartbeat_ok = true;
    oliviauth::session_available = true;
    oliviauth::live_session = false;
    oliviauth::failures_remaining = 0;
    oliviauth::calls = 0;
    oliviauth::checks = 0;
    oliviauth::inits = 0;
    oliviauth::closes = 0;
}
void login(skinchanger::LicenseClient& client, Clock::time_point now) {
    client.submit("TEST-VALID");
    settle(client, now);
    assert(client.authenticated());
}
void tick(skinchanger::LicenseClient& client, Clock::time_point at) {
    client.poll(at);
    settle(client, at);
}
int main() {
    const auto now = Clock::now();
    reset();
    {
        skinchanger::LicenseClient client;
        assert(!client.authenticated());
        client.submit("   ");
        assert(!client.busy() && oliviauth::calls == 0);
        oliviauth::init_ok = false;
        client.submit("TEST-VALID");
        settle(client, now);
        assert(!client.authenticated() && oliviauth::calls == 0);
        assert(client.status().find("ainda nao foi validada") != std::string::npos);
        oliviauth::init_ok = true;
        client.submit("TEST-INVALID");
        settle(client, now);
        assert(!client.authenticated());
        assert(client.status().find("nao confirmou a licenca") != std::string::npos);
        // Valid key without subscription leaves a live session behind ...
        oliviauth::subscribed = false;
        client.submit("TEST-VALID");
        settle(client, now);
        assert(!client.authenticated() && oliviauth::live_session);
        // ... which must be closed before the next attempt, or license() is refused.
        oliviauth::subscribed = true;
        client.submit("  TEST-VALID  ");
        settle(client, now);
        assert(client.authenticated() && oliviauth::closes == 1);
        const int calls = oliviauth::calls;
        client.submit("TEST-INVALID");
        assert(!client.busy() && oliviauth::calls == calls);
        client.poll(now + 14s);
        assert(!client.busy() && oliviauth::checks == 0);
        tick(client, now + 15s);
        assert(client.authenticated() && oliviauth::checks == 1);
        tick(client, now + 30s);
        assert(client.authenticated() && oliviauth::checks == 2);
    }
    std::cout << "PASS: authentication, stale-session cleanup and renewal every 15 seconds.\n";
    reset();
    {
        skinchanger::LicenseClient client;
        login(client, now);
        // Two isolated failures in a row keep the menu open; success resets the count.
        oliviauth::failures_remaining = 2;
        tick(client, now + 15s);
        assert(client.authenticated());
        tick(client, now + 30s);
        assert(client.authenticated());
        tick(client, now + 45s);
        assert(client.authenticated() && oliviauth::checks == 3);
        oliviauth::failures_remaining = 2;
        tick(client, now + 60s);
        tick(client, now + 75s);
        tick(client, now + 90s);
        assert(client.authenticated() && oliviauth::checks == 6);
        // Renewals never come faster than one per 15 s, even while failing.
        oliviauth::failures_remaining = 1;
        tick(client, now + 105s);
        client.poll(now + 110s);
        assert(!client.busy() && oliviauth::checks == 7);
    }
    std::cout << "PASS: transient renewal failures are tolerated without extra requests.\n";
    reset();
    {
        skinchanger::LicenseClient client;
        login(client, now);
        oliviauth::heartbeat_ok = false;
        tick(client, now + 15s);
        tick(client, now + 30s);
        assert(client.authenticated());
        tick(client, now + 45s);
        assert(!client.authenticated() && oliviauth::checks == 3);
        client.poll(now + 90s);
        assert(!client.busy() && oliviauth::checks == 3);
        // The lost session is still open in the SDK; re-entering the key must work.
        assert(oliviauth::live_session);
        oliviauth::heartbeat_ok = true;
        login(client, now + 100s);
        assert(oliviauth::closes == 1 && oliviauth::inits == 2);
    }
    std::cout << "PASS: persistent failure locks the menu and re-login succeeds.\n";
    reset();
    {
        skinchanger::LicenseClient client;
        login(client, now);
        oliviauth::subscribed = false;
        tick(client, now + 15s);
        assert(!client.authenticated() && oliviauth::checks == 1);
    }
    reset();
    {
        skinchanger::LicenseClient client;
        login(client, now);
        oliviauth::session_available = false;
        tick(client, now + 15s);
        assert(!client.authenticated() && oliviauth::checks == 0);
    }
    std::cout << "PASS: expired subscription and missing session stop access.\n";
}
