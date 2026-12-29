// language: C++, file: main.cpp, target: Windows 10/11, MSVC x64
// Overlay host for the rebuilt menu.
//
// The shipped app composites a D3D11 swapchain onto the desktop with
// DwmExtendFrameIntoClientArea + DXGI_ALPHA_MODE_PREMULTIPLIED. That alpha mode
// is only legal on a *composition* swapchain (CreateSwapChainForComposition),
// which is what this host does, hosted through DirectComposition on a window
// carrying WS_EX_NOREDIRECTIONBITMAP. The perceptible result is identical to
// the original: a translucent panel floating over the game with no window
// chrome and no opaque rectangle behind it.
//
// Hotkey defaults to Insert and is persisted in menu_key.cfg (same file name
// the original writes) in %LOCALAPPDATA%\UltraSkinChanger, see settings_dir().
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <shellapi.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>

#include "imgui.h"
#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"

#include "catalog.h"
#include "textures.h"
#include "theme.h"
#include "ui.h"
#include "menu_hotkeys.h"
#include "license_screen.h"
#include "executable_name.h"
#include "bundle_extract.h"
#include "settings_location.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "dwmapi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {

ID3D11Device*           g_device    = nullptr;
ID3D11DeviceContext*    g_context   = nullptr;
IDXGISwapChain1*        g_swapchain = nullptr;
ID3D11RenderTargetView* g_rtv       = nullptr;
IDCompositionDevice*    g_dcomp     = nullptr;
IDCompositionTarget*    g_target    = nullptr;
IDCompositionVisual*    g_visual    = nullptr;

HWND  g_hwnd = nullptr;
bool  g_running = true;
bool  g_imgui_ready = false;
std::wstring g_executable_path;
skinchanger::ui::Context g_ctx;

// Every step below can fail on a machine without a usable GPU path, so each
// HRESULT is written to host.log next to the exe instead of dying silently.
void log_line(const char* what, HRESULT hr) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), "%-28s hr=0x%08lX\n", what,
                  static_cast<unsigned long>(hr));
    OutputDebugStringA(buf);
    FILE* f = nullptr;
    if (fopen_s(&f, "host.log", "a") == 0 && f) {
        fputs(buf, f);
        fclose(f);
    }
}

// Directory of the running executable, used for assets\ and data\ lookups and
// for the two persisted cfg files.
std::string exe_dir() {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string p(buf);
    const size_t slash = p.find_last_of("\\/");
    return slash == std::string::npos ? std::string(".") : p.substr(0, slash);
}

// The EXE is a GUI program, but a console can still get attached to it
// (AllocConsole from a loaded module/protector). Hide and detach it; a console
// shared with another process (launched from a terminal) is only detached.
void hide_own_console() {
    const HWND console = GetConsoleWindow();
    if (!console) return;
    DWORD processes[2] = {};
    if (GetConsoleProcessList(processes, 2) <= 1) ShowWindow(console, SW_HIDE);
    FreeConsole();
}

LONG_PTR g_ex_style = 0;

void set_menu_window_visible(bool visible) {
    if (!visible) {
        if (GetCapture() == g_hwnd) ReleaseCapture();
        ShowWindow(g_hwnd, SW_HIDE);
        SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE,
            g_ex_style | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
    } else {
        SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, g_ex_style);
        ShowWindow(g_hwnd, IsIconic(g_hwnd) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(g_hwnd);
    }
}

LRESULT WINAPI wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (!g_ctx.state.open && msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (g_imgui_ready && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp))
        return true;

    switch (msg) {
    case WM_NCHITTEST: {
        const LRESULT hit = DefWindowProcW(hwnd, msg, wp, lp);
        POINT point{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
        ScreenToClient(hwnd, &point);
        if (hit == HTCLIENT && point.y >= 0 && point.y < 53 && point.x < 285)
            return HTCAPTION;
        return hit;
    }
    case WM_SYSCOMMAND:
        if ((wp & 0xfff0) == SC_KEYMENU) return 0;   // swallow alt-menu
        break;
    case WM_SIZE:
        if (g_device && g_swapchain && wp != SIZE_MINIMIZED) {
            const UINT w = LOWORD(lp);
            const UINT h = HIWORD(lp);
            if (w == 0 || h == 0) return 0;
            if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; }
            g_context->OMSetRenderTargets(0, nullptr, nullptr);
            const HRESULT hr = g_swapchain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0);
            if (FAILED(hr)) log_line("ResizeBuffers", hr);
            ID3D11Texture2D* back = nullptr;
            if (SUCCEEDED(g_swapchain->GetBuffer(0, IID_PPV_ARGS(&back)))) {
                const HRESULT target_hr=g_device->CreateRenderTargetView(back, nullptr, &g_rtv);
                if (FAILED(target_hr)) log_line("Resize render target",target_hr);
                back->Release();
            }
            if (!g_rtv) { log_line("Missing render target",E_FAIL); g_running=false; }
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_ERASEBKGND:
        return 1;   // the swapchain owns every pixel
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void destroy_device() {
    if (g_visual)    { g_visual->Release();    g_visual = nullptr; }
    if (g_target)    { g_target->Release();    g_target = nullptr; }
    if (g_dcomp)     { g_dcomp->Release();     g_dcomp = nullptr; }
    if (g_rtv)       { g_rtv->Release();       g_rtv = nullptr; }
    if (g_swapchain) { g_swapchain->Release(); g_swapchain = nullptr; }
    if (g_context)   { g_context->Release();   g_context = nullptr; }
    if (g_device)    { g_device->Release();    g_device = nullptr; }
}

bool create_device_and_swapchain(HWND hwnd) {
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

    D3D_FEATURE_LEVEL wanted[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
                                   D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_11_0;

    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                   wanted, _ARRAYSIZE(wanted), D3D11_SDK_VERSION,
                                   &g_device, &got, &g_context);
    if (FAILED(hr)) {
        log_line("D3D11CreateDevice(hwnd)", hr);
        // Software rasterizer keeps the menu visible on machines with no GPU.
        flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
                               wanted, _ARRAYSIZE(wanted), D3D11_SDK_VERSION,
                               &g_device, &got, &g_context);
        if (FAILED(hr)) { log_line("D3D11CreateDevice(warp)", hr); return false; }
    }

    IDXGIDevice* dxgi = nullptr;
    hr = g_device->QueryInterface(IID_PPV_ARGS(&dxgi));
    if (FAILED(hr)) { log_line("QI IDXGIDevice", hr); return false; }

    IDXGIAdapter* adapter = nullptr;
    hr = dxgi->GetAdapter(&adapter);
    if (FAILED(hr) || !adapter) { log_line("GetAdapter", hr); dxgi->Release(); return false; }

    IDXGIFactory2* factory = nullptr;
    hr = adapter->GetParent(IID_PPV_ARGS(&factory));
    adapter->Release();
    if (FAILED(hr)) { log_line("QI IDXGIFactory2", hr); dxgi->Release(); return false; }

    RECT rc{};
    GetClientRect(hwnd, &rc);

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width            = static_cast<UINT>(rc.right - rc.left);
    sd.Height           = static_cast<UINT>(rc.bottom - rc.top);
    sd.Format           = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.Stereo           = FALSE;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount      = 2;
    sd.Scaling          = DXGI_SCALING_STRETCH;
    sd.SwapEffect       = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.AlphaMode        = DXGI_ALPHA_MODE_PREMULTIPLIED;

    hr = factory->CreateSwapChainForComposition(g_device, &sd, nullptr, &g_swapchain);
    factory->Release();
    if (FAILED(hr)) { log_line("CreateSwapChainForComposition", hr); dxgi->Release(); return false; }

    hr = DCompositionCreateDevice(dxgi, IID_PPV_ARGS(&g_dcomp));
    dxgi->Release();
    if (FAILED(hr)) { log_line("DCompositionCreateDevice", hr); return false; }

    hr = g_dcomp->CreateTargetForHwnd(hwnd, TRUE, &g_target);
    if (FAILED(hr)) { log_line("CreateTargetForHwnd", hr); return false; }

    hr = g_dcomp->CreateVisual(&g_visual);
    if (FAILED(hr)) { log_line("CreateVisual", hr); return false; }

    hr = g_visual->SetContent(g_swapchain);
    if (FAILED(hr)) { log_line("SetContent",hr); return false; }
    hr = g_target->SetRoot(g_visual);
    if (FAILED(hr)) { log_line("SetRoot",hr); return false; }
    hr = g_dcomp->Commit();
    if (FAILED(hr)) { log_line("DComp Commit", hr); return false; }

    ID3D11Texture2D* back = nullptr;
    hr = g_swapchain->GetBuffer(0, IID_PPV_ARGS(&back));
    if (FAILED(hr)) { log_line("GetBuffer(0)", hr); return false; }
    g_device->CreateRenderTargetView(back, nullptr, &g_rtv);
    back->Release();

    return g_rtv != nullptr;
}

// Polls the menu key with GetAsyncKeyState on a rising edge, the same test the
// shipped build does through its keybinding helper (thunk_FUN_141309090).
bool poll_key(int vk, bool& down) {
    const bool now = (GetAsyncKeyState(vk) & 0x8000) != 0;
    const bool edge = now && !down;
    down = now;
    return edge;
}

bool save_preview(const std::string& root) {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Texture2D> source, staging;
    if (FAILED(g_swapchain->GetBuffer(0, IID_PPV_ARGS(&source)))) return false;
    D3D11_TEXTURE2D_DESC desc{}; source->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ; desc.MiscFlags = 0;
    if (FAILED(g_device->CreateTexture2D(&desc, nullptr, &staging))) return false;
    g_context->CopyResource(staging.Get(), source.Get());
    D3D11_MAPPED_SUBRESOURCE pixels{};
    if (FAILED(g_context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &pixels))) return false;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                 IID_PPV_ARGS(&factory));
    const auto path = (std::filesystem::path(root) / "preview.png").wstring();
    if (SUCCEEDED(hr)) hr = factory->CreateStream(&stream);
    if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (SUCCEEDED(hr)) hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, nullptr);
    if (SUCCEEDED(hr)) hr = frame->Initialize(nullptr);
    if (SUCCEEDED(hr)) hr = frame->SetSize(desc.Width, desc.Height);
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
    if (SUCCEEDED(hr) && !IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA)) hr = E_FAIL;
    std::vector<BYTE> bgra(static_cast<size_t>(desc.Width) * desc.Height * 4);
    if (SUCCEEDED(hr)) {
        for (UINT y = 0; y < desc.Height; ++y) {
            const BYTE* src = static_cast<BYTE*>(pixels.pData) + y * pixels.RowPitch;
            BYTE* dst = bgra.data() + static_cast<size_t>(y) * desc.Width * 4;
            for (UINT x = 0; x < desc.Width; ++x) {
                dst[4*x] = src[4*x+2]; dst[4*x+1] = src[4*x+1];
                dst[4*x+2] = src[4*x]; dst[4*x+3] = src[4*x+3];
            }
        }
        hr = frame->WritePixels(desc.Height, desc.Width * 4,
            static_cast<UINT>(bgra.size()), bgra.data());
    }
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = encoder->Commit();
    g_context->Unmap(staging.Get(), 0);
    log_line("save_preview", hr);
    return SUCCEEDED(hr);
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR args, int) {
    SetProcessDPIAware();
    hide_own_console();
    wchar_t executable_path[32768]{};
    const DWORD path_length = GetModuleFileNameW(nullptr, executable_path, _countof(executable_path));
    if (!path_length || path_length >= _countof(executable_path)) return 1;
    g_executable_path.assign(executable_path, path_length);
    std::string root = exe_dir();
    const bool preview = args && wcsstr(args, L"--preview");
    const bool visibility_check = args && wcsstr(args, L"--visibility-check");
    skinchanger::ui::LicenseScreen license_screen;
    skinchanger::LicenseClient license;
    bool license_window = true;
    int preview_frames = 0;
    int visibility_frames = 0;
    bool preview_ok = true;
    std::string bundle_error;
    if (!skinchanger::prepare_bundle(root, bundle_error)) {
        MessageBoxA(nullptr, bundle_error.c_str(), "Falha ao preparar arquivos", MB_OK | MB_ICONERROR);
        return 2;
    }
    g_ctx.bridge.init(root);
    if (args && wcsstr(args, L"--package-check")) {
        skinchanger::Catalog check;
        const bool catalog_ok = skinchanger::load_catalog(check, root + "\\data");
        const bool fonts_ok = std::filesystem::exists(std::filesystem::path(root) / "assets/Nunito-SemiBold.ttf") &&
                              std::filesystem::exists(std::filesystem::path(root) / "assets/Nunito-Bold.ttf");
        return catalog_ok && fonts_ok && g_ctx.bridge.ready() ? 0 : 5;
    }


    // ---- window ----------------------------------------------------------
    // WS_EX_NOREDIRECTIONBITMAP: no GDI redirection surface, so the only thing
    // painted is the composition visual. Without it the desktop paints an
    // opaque black rect behind the menu.
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = inst;
    wc.hIcon         = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm       = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1),
        IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"BloodStrikeSkinChanger";
    RegisterClassExW(&wc);

    const int sw = GetSystemMetrics(SM_CXSCREEN);
    const int sh = GetSystemMetrics(SM_CYSCREEN);

    g_ex_style = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP;

    g_hwnd = CreateWindowExW(
        static_cast<DWORD>(g_ex_style),
        wc.lpszClassName, L"Skin changer para Blood Strike",
        WS_POPUP,
        (sw - license_screen.width) / 2,
        (sh - license_screen.height) / 2,
        license_screen.width, license_screen.height,
        nullptr, nullptr, inst, nullptr);
    if (!g_hwnd) return 1;

    if (!create_device_and_swapchain(g_hwnd)) {
        MessageBoxA(nullptr, "Falha ao criar o dispositivo D3D11.\nVeja host.log ao lado do executavel.",
                    "Skin changer", MB_ICONERROR);
        destroy_device();
        DestroyWindow(g_hwnd);
        return 1;
    }

    // ---- imgui -----------------------------------------------------------
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;              // no imgui.ini next to the exe
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    skinchanger::ui::apply_style();
    const bool win32_ready=ImGui_ImplWin32_Init(g_hwnd);
    const bool dx11_ready=win32_ready && ImGui_ImplDX11_Init(g_device, g_context);
    if (!dx11_ready) {
        log_line("ImGui initialization",E_FAIL);
        if(win32_ready)ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();destroy_device();DestroyWindow(g_hwnd);
        UnregisterClassW(wc.lpszClassName,inst);
        return 1;
    }
    g_imgui_ready = true;

    g_ctx.device   = g_device;
    g_ctx.data_dir = root + "\\data";
    std::vector<std::string> migration_errors;
    const std::string settings = skinchanger::settings_dir(root, migration_errors);
    for (const auto& error : migration_errors) log_line(error.c_str(), E_FAIL);
    g_ctx.root_dir = settings;
    license_screen.load_saved(settings);

    skinchanger::load_catalog(g_ctx.catalog, g_ctx.data_dir);
    skinchanger::ui::init_fonts(g_ctx, root + "\\assets");
    ImGui_ImplDX11_InvalidateDeviceObjects();
    ImGui_ImplDX11_CreateDeviceObjects();
    skinchanger::ui::init_textures(g_ctx, root + "\\assets");
    skinchanger::ui::load_settings(g_ctx, settings);

    // Open state starts from the hotkey: the menu is visible on launch so it can
    // be seen, and Insert toggles it like the shipped build.
    g_ctx.state.open = true;
    g_ctx.state.visible = 1.0f;
    if (args && wcsstr(args, L"--sky")) g_ctx.state.active_tab = 5;
    if (args && wcsstr(args, L"--heroes")) g_ctx.state.active_tab = 7;
    if (args && wcsstr(args, L"--rifle")) g_ctx.state.active_tab = 0;
    if (args && wcsstr(args, L"--melee")) g_ctx.state.active_tab = 6;
    if(args && wcsstr(args,L"--fireborn")){
        g_ctx.state.active_tab=6;
        for(int i:g_ctx.catalog.by_category[6])if(g_ctx.catalog.entries[i].name=="Fireborn"){
            g_ctx.state.sel_entry[6]=i;
            if(!g_ctx.catalog.entries[i].skins.empty()){
                const auto id=g_ctx.catalog.entries[i].skins.front().item_id;
                g_ctx.state.selected_item_id=id;g_ctx.bridge.choose_style(id,1,0);g_ctx.bridge.remember(id);
            }
        }
    }
    if(args&&wcsstr(args,L"--gallery"))g_ctx.state.artifact_gallery=true;

    ShowWindow(g_hwnd, SW_SHOWDEFAULT);
    UpdateWindow(g_hwnd);

    skinchanger::MenuHotkeys menu_hotkeys;
    bool menu_window_visible = true;
    auto last = std::chrono::steady_clock::now();

    while (g_running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) g_running = false;
        }
        if (!g_running) break;
        const auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        if (dt > 0.1f) dt = 0.1f;   // a hitch must not fling the animations

        license.poll();
        if (license_screen.update(license, dt)) hide_own_console();
        const bool require_license = license_screen.showing(license);
        if (license_window != require_license) {
            license_window = require_license;
            const int width = require_license ? license_screen.width : static_cast<int>(theme::kWindowW);
            const int height = require_license ? license_screen.height : static_cast<int>(theme::kWindowH);
            RECT position{}; GetWindowRect(g_hwnd, &position);
            SetWindowPos(g_hwnd, nullptr,
                position.left + (position.right-position.left-width)/2,
                position.top + (position.bottom-position.top-height)/2,
                width, height, SWP_NOZORDER | SWP_NOACTIVATE);
            if (require_license) {
                g_ctx.state.auto_apply = false;
                g_ctx.state.open = true;
                set_menu_window_visible(true);
                menu_window_visible = true;
            }
        }
        g_ctx.bridge.poll();
        if (g_ctx.bridge.take_catalog_change()) {
            skinchanger::Catalog refreshed;
            if (skinchanger::load_catalog(refreshed,g_ctx.data_dir) && g_ctx.bridge.reload_targets()) {
                g_ctx.catalog=std::move(refreshed);
                for (auto& selection:g_ctx.state.sel_entry) selection=-1;
                g_ctx.state.selected_item_id=0;
                g_ctx.state.selected_card_key.clear();
                g_ctx.state.selected_hero=-1;
                g_ctx.state.novidades_only=true;
                g_ctx.state.show_camos=false;
                g_ctx.state.artifact_gallery=false;
                g_ctx.state.skin_filter[0]=0;
                g_ctx.state.weapon_filter[0]=0;
                g_ctx.state.status="Catalogo recarregado; filtro de novidades ativado.";
            } else g_ctx.state.status="Falha ao recarregar o catalogo. Reabra o menu.";
        }
        skinchanger::ui::poll_game(g_ctx);
        g_ctx.bridge.maintain_hero(!require_license && license.authenticated() && g_ctx.state.game_pid != 0);
        if (g_ctx.state.elevate_requested && !g_ctx.bridge.busy()) {
            g_ctx.state.elevate_requested = false;
            const auto directory = std::filesystem::path(g_executable_path).parent_path().wstring();
            SHELLEXECUTEINFOW launch{}; launch.cbSize = sizeof(launch);
            launch.hwnd = g_hwnd; launch.lpVerb = L"runas";
            launch.lpFile = g_executable_path.c_str(); launch.lpDirectory = directory.c_str(); launch.nShow = SW_SHOWNORMAL;
            if (ShellExecuteExW(&launch)) { g_running = false; break; }
            g_ctx.state.status = "Reabertura como administrador nao concluida.";
        }

        if (!require_license && menu_hotkeys.update((GetAsyncKeyState(VK_INSERT)&0x8000)!=0,
                (GetAsyncKeyState(VK_F7)&0x8000)!=0,
                (GetAsyncKeyState(g_ctx.state.menu_key)&0x8000)!=0)) {
            if (IsIconic(g_hwnd)) {
                ShowWindow(g_hwnd, SW_RESTORE);
                g_ctx.state.open = true;
            } else g_ctx.state.open = !g_ctx.state.open;
        }

        if (g_ctx.state.unload_requested) {
            g_ctx.state.unload_requested = false;
            g_running = false;
            break;
        }
        if (g_ctx.state.minimize_requested) {
            g_ctx.state.minimize_requested = false;
            ShowWindow(g_hwnd, SW_MINIMIZE);
        }

        if (menu_window_visible != g_ctx.state.open) {
            set_menu_window_visible(g_ctx.state.open);
            menu_window_visible = g_ctx.state.open;
        }
        // Keep polling Insert and the bridge while the native window is hidden.
        if (!g_ctx.state.open || IsIconic(g_hwnd)) { Sleep(10); continue; }

        if (visibility_check && ++visibility_frames == 10) {
            SetCapture(g_hwnd);
            g_ctx.state.open = false;
            set_menu_window_visible(false);
            const bool hidden = !IsWindowVisible(g_hwnd);
            const bool released = GetCapture() != g_hwnd;
            RECT bounds{}; GetWindowRect(g_hwnd, &bounds);
            const POINT center{(bounds.left + bounds.right)/2, (bounds.top + bounds.bottom)/2};
            const HWND receiver = WindowFromPoint(center);
            const bool passthrough = receiver != g_hwnd &&
                (!receiver || !IsChild(g_hwnd, receiver));
            const bool transparent_hit = SendMessageW(g_hwnd, WM_NCHITTEST, 0,
                MAKELPARAM(static_cast<short>(center.x), static_cast<short>(center.y))) == HTTRANSPARENT;
            g_ctx.state.open = true;
            set_menu_window_visible(true);
            const bool reopened = IsWindowVisible(g_hwnd) &&
                !(GetWindowLongPtrW(g_hwnd,GWL_EXSTYLE) & WS_EX_NOACTIVATE);
            preview_ok = hidden && released && passthrough && transparent_hit && reopened;
            std::ofstream report(std::filesystem::path(root)/"visibility_test.json");
            report << "{\"passed\":" << (preview_ok?"true":"false")
                   << ",\"native_window_hidden\":" << (hidden?"true":"false")
                   << ",\"mouse_capture_released\":" << (released?"true":"false")
                   << ",\"center_routes_outside_overlay\":" << (passthrough?"true":"false")
                   << ",\"hidden_hit_test_transparent\":" << (transparent_hit?"true":"false")
                   << ",\"native_window_reopened\":" << (reopened?"true":"false") << "}";
            g_running = false;
            break;
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ImGui::GetIO().FontGlobalScale = require_license ? 1.0f : g_ctx.state.ui_scale;
        if (require_license) license_screen.render(g_ctx, license);
        else skinchanger::ui::render(g_ctx, dt);
        ImGui::Render();

        const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_context->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (preview && ++preview_frames == 10) {
            preview_ok = save_preview(root);
            g_running = false;
        }
        const HRESULT present_hr=g_swapchain->Present(1, 0);
        if(FAILED(present_hr)) {
            log_line("Present",present_hr);
            preview_ok=false;g_running=false;
        }

        Sleep(1);
    }

    skinchanger::ui::save_settings(g_ctx, settings);

    skinchanger::ui::shutdown(g_ctx);
    g_imgui_ready = false;
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    destroy_device();
    DestroyWindow(g_hwnd);
    UnregisterClassW(wc.lpszClassName, inst);
    return preview_ok ? 0 : 2;
}
