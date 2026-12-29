# OliviaAuth C++ SDK

This SDK is generated for one OliviaAuth application. Keep `OliviaAuth.lib`
linked into your executable or DLL and ship the matching `OliviaAuth.dll` with
the module that uses it.
Dashboard SDK downloads include an app-specific OliviaAuth.dll generated, bound,
and signed by OliviaShield.

## Visual Studio

Open `examples/quick_start.vcxproj` in Visual Studio 2022 and build `Release|x64`.
The project already links `lib/x64/OliviaAuth.lib` and copies `bin/x64/OliviaAuth.dll`
beside the executable.

To add OliviaAuth to your own project:

1. Add `include/` to C/C++ additional include directories.
2. Add `lib/x64/` to linker additional library directories.
3. Add `OliviaAuth.lib` to linker additional dependencies.
4. Copy `bin/x64/OliviaAuth.dll` beside your `.exe` or beside the plugin DLL
   that calls OliviaAuth.

If your OliviaAuth integration lives in a DLL loaded by another host process,
the SDK first looks beside that DLL, then beside the host executable. You can
also force a location before calling `init()`:

```cpp
oliviauth::set_dll_path(R"(C:\Path\To\OliviaAuth.dll)");
// or:
oliviauth::set_runtime_directory(R"(C:\Path\To\Your\Runtime)");
```

## Minimal Code

```cpp
#include <oliviauth.h>
#include <xor.h>

#include <iostream>

int main() {
    oliviauth::install_crash_handler();
    oliviauth::set_error_display(oliviauth::ErrorDisplay::Silent);

    if (!oliviauth::init(RXorScoped("1.0.0").get(), oliviauth::Mode::Socket)) {
        std::cerr << oliviauth::diagnostic_report();
        return 1;
    }
    if (!oliviauth::license(RXorScoped("XXXX-XXXX-XXXX-XXXX").get())) {
        std::cerr << oliviauth::last_error() << RXorScoped("\n").get();
        return 1;
    }
}
```

The DLL contains owner id, app name, server URL, encryption keys, SSL pin,
transport configuration, and HWID generation. Your app only passes version and
credentials. The `mode` argument is accepted for API compatibility; the
dashboard-generated DLL owns the runtime transport configuration. Omitting the
HWID parameter uses automatic HWID; passing `""` intentionally authenticates
without HWID.

The SDK provides `const char*` overloads for `login()` and `license()`. Calls such as
`license(RXorScoped(...).get())` pass the scoped buffer directly to the runtime,
without first materializing another `std::string`. Existing `std::string` overloads
remain available; the SDK does not own or wipe a caller's string object.

For app variables, `OliviaSession::with_app_var_json(name, callback)` and
`OliviaSession::with_all_app_vars_json(callback)` pass raw UTF-8 JSON as a
`const char*` plus length. The SDK-owned stack buffer is wiped after the callback
returns or throws, and output without a bounded NUL terminator is rejected. Consume
the pointer only inside the callback; any copy the application makes remains its
responsibility. Existing `get_app_var()` and `get_all_app_vars()` remain available
for compatibility and return parsed values that the caller can retain.

For forwarding the session bearer token, prefer
`OliviaSession::with_session_id(callback)`: its temporary stack buffer is wiped when
the callback returns or throws. `session_id()` remains for compatibility and returns
a caller-owned `std::string`, which the SDK cannot erase after returning it.

### Runtime security events

The Shield loader monitors DLL loads after its baseline and reports private
executable memory regions that appear later. Register a handler before normal
authentication to observe the events:

```cpp
oliviauth::set_security_event_handler([](const OliviaSecurityEvent& event) {
    if (event.code == OliviaSecurityEventCode::ModuleLoaded) {
        // A DLL was loaded; this can be a normal dependency.
    } else if (event.code == OliviaSecurityEventCode::CodeInjected) {
        // A new private executable region appeared; JITs can cause this too.
    }
});
```

Use `get_security_event_stats()` to read counts for debug, tamper, pause, VM,
private executable regions, loaded modules, and events dropped when the bounded
queue fills. DLLs that expose only the earlier stats ABI return zero for the four
new counters. Events are observations, not a maliciousness verdict;
the runtime does not terminate the app for them. The callback runs on a monitor
thread, receives a path valid only during the callback, and should return
quickly. Do not unload OliviaAuth from inside the callback. The detector is
always armed by the Shield runtime; registering a handler controls only delivery
to the application. Legacy DLLs without these optional exports continue to load,
and the SDK function returns `false` when the event API is unavailable.

## Shield protocol 2

When a Shield runtime reports protocol 2, `login()` and `license()` pass the
authenticated session to `olivia_shield_unlock` before returning success. A
denied or unavailable unlock makes authentication return false and clears the
local session. The SDK starts a worker that renews both Olivia Auth and Shield
before the runtime-token TTL expires. `OliviaSession::heartbeat()` remains
available; calls within 12 seconds of a successful V2 heartbeat reuse that
recent result, and other calls serialize with the worker. The 12-second spacing
leaves margin under the key service's default six-heartbeats-per-minute limit.
The runtime binds one authenticated session hash per process; a different
session cannot replace it, and switching sessions requires restarting the
process. When a new authentication is accepted for that same binding, the SDK
joins the previous renewal worker before starting its replacement.
The V2 stub
has its own monotonic lease deadline and terminates the protected process if
the lease expires or a heartbeat is denied. Explicitly finalizing or closing
the active V2 session also terminates the process because protected code may
already be executing. The SDK hook fixture verifies the automatic worker with
mocked runtime exports; it does not replace an integration run with the signed
OliviaAuth.dll and a generated wheel. Complete that runtime validation before
distribution.

Legacy SDK/runtime pairs without the optional
`olivia_shield_protocol_version` export keep their current flow. The V2 SDK
hooks and a matching Windows loader implementation have passed local tests for
handshake, `.olvprot` decryption, and heartbeat. V2 remains opt-in; use it only
with the matching signed and allowlisted loader package. The build and service
defaults remain on protocol 1 during migration.

### Authenticated data overlay (experimental)

When a V2 build includes an encrypted data file overlay, retrieve it after `login()` or
`license()` succeeds:

```cpp
if (auto* session = oliviauth::session()) {
    const bool consumed = session->with_protected_payload(
        [](const uint8_t* bytes, size_t size) {
            consume_protected_data(bytes, size);
        });
    if (!consumed) {
        // No authorized overlay payload was available.
    }
}
```

`with_protected_payload` keeps the SDK-owned copy scoped to the callback and securely
clears it on normal return or exception unwinding. Do not retain the pointer or make
another copy. `protected_payload()` remains available for compatibility, but its returned
move-only buffer stays plaintext until it leaves scope. The application and its libraries
can still create copies, and a process controlled by an attacker can inspect plaintext
while it is being used. The VxLang 2.6.1.1 + Shield V2 overlay composition passed the local
authorization, payload, and heartbeat fixture; it remains experimental until the signed
release artifact and production service are validated.
