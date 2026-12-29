#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <cwchar>
#include <filesystem>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "resources.h"
#include "ui.h"
#ifdef SKINCHANGER_VIEWER_OLIVIA
#include "license_screen.h"
#include <oliviauth.h>
#endif

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {

using Microsoft::WRL::ComPtr;
namespace ui = skinchanger::ui;

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(window, message, wparam, lparam))
        return 1;
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

struct Renderer {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swap_chain;
    ComPtr<ID3D11RenderTargetView> target;

    bool init(HWND window) {
        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferCount = 2;
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow = window;
        desc.SampleDesc.Count = 1;
        desc.Windowed = TRUE;
        for (auto driver : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
            const auto hr = D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, 0,
                nullptr, 0, D3D11_SDK_VERSION, &desc, swap_chain.ReleaseAndGetAddressOf(),
                device.ReleaseAndGetAddressOf(), nullptr, context.ReleaseAndGetAddressOf());
            if (SUCCEEDED(hr)) break;
        }
        ComPtr<ID3D11Texture2D> buffer;
        return swap_chain && SUCCEEDED(swap_chain->GetBuffer(0, IID_PPV_ARGS(&buffer))) &&
            SUCCEEDED(device->CreateRenderTargetView(buffer.Get(), nullptr, &target));
    }

    template<class DrawContent>
    void draw(DrawContent draw_content) {
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        draw_content();
        ImGui::Render();
        const float background[] = {0.035f, 0.035f, 0.05f, 1.0f};
        context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        context->ClearRenderTargetView(target.Get(), background);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }
};

bool verify_resources(ui::Context& menu) {
    const auto& catalog = menu.catalog;
    const auto hero = std::find_if(catalog.characters.begin(), catalog.characters.end(),
        [](const auto& item) { return item.hero > 0 && item.base_portrait_index >= 0; });
    if (hero == catalog.characters.end() || !menu.catalog_images.blob_texture(hero->base_portrait_index))
        return false;
    if (!menu.logo || !menu.tab_icon[0]) return false;
    for (const auto& entry : catalog.entries)
        for (const auto& skin : entry.skins)
            if (skin.image_index >= 0 && menu.catalog_images.blob_texture(skin.image_index))
                return true;
    return false;
}

int run(HWND window, int show, bool self_test) {
    Renderer renderer;
    if (!renderer.init(window)) return 2;
    ui::Context menu;
    wchar_t executable[32768]{};
    const DWORD path_length=GetModuleFileNameW(nullptr,executable,_countof(executable));
    const auto settings_dir=std::filesystem::path(executable).parent_path().string();
    if(!self_test && path_length && path_length<_countof(executable))
        ui::load_settings(menu,settings_dir);
#ifdef SKINCHANGER_VIEWER_OLIVIA
    ui::LicenseScreen license_screen;
    skinchanger::LicenseClient license;
#endif
    menu.device = renderer.device.Get();
    if (!skinchanger::load_catalog(menu.catalog, {}) || menu.catalog.entries.empty() ||
        menu.catalog.characters.empty()) return 3;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ui::apply_style();
    const bool fonts = !skinchanger::viewer::resource(RES_FONT_BOLD).empty() &&
        !skinchanger::viewer::resource(RES_FONT_SEMIBOLD).empty() && ui::init_fonts(menu, {});
    const bool textures = fonts && ui::init_textures(menu, {});
    const bool win32 = textures && ImGui_ImplWin32_Init(window);
    const bool dx11 = win32 && ImGui_ImplDX11_Init(renderer.device.Get(), renderer.context.Get());
    int result = 4;
    auto draw = [&] {
#ifdef SKINCHANGER_VIEWER_OLIVIA
        if (!license.authenticated()) {
            const ImVec2 size = ImGui::GetIO().DisplaySize;
            license_screen.render(menu, license, ImVec2(
                (size.x - license_screen.width) * 0.5f, (size.y - license_screen.height) * 0.5f));
            return;
        }
#endif
        ui::render(menu, ImGui::GetIO().DeltaTime);
    };
    if (dx11 && ImGui_ImplDX11_CreateDeviceObjects()) {
        if (self_test) {
            result = verify_resources(menu) ? 0 : 5;
            if (!result) {
#ifdef SKINCHANGER_VIEWER_OLIVIA
                const auto dll = oliviauth::detail::join_dll_path(oliviauth::detail::exe_directory());
                char error[512]{};
                if (olivia_bound_verify_dll(dll.c_str(), error, sizeof(error)) != 1) result = 7;
                license.submit("");
                if (license.authenticated() || license.busy() || license.status().empty()) result = 8;
                renderer.draw(draw);
#else
                renderer.draw(draw);
                menu.state.active_tab = 0;
                renderer.draw(draw);
#endif
            }
        } else {
            ShowWindow(window, show);
            result = 0;
            while (!menu.state.unload_requested) {
                MSG message{};
                while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                    if (message.message == WM_QUIT) goto finished;
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
#ifdef SKINCHANGER_VIEWER_OLIVIA
                license.poll();
#endif
                if (IsIconic(window)) {
                    MsgWaitForMultipleObjectsEx(0,nullptr,100,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                    continue;
                }
                renderer.draw(draw);
                if (FAILED(renderer.swap_chain->Present(1, 0))) {
                    result = 6;
                    break;
                }
                if (menu.state.minimize_requested) {
                    menu.state.minimize_requested = false;
                    ShowWindow(window, SW_MINIMIZE);
                }
            }
        }
    }
finished:
    if(!self_test && path_length && path_length<_countof(executable))
        ui::save_settings(menu,settings_dir);
    ui::shutdown(menu);
    if (dx11) ImGui_ImplDX11_Shutdown();
    if (win32) ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    return result;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int show) {
    const bool self_test = std::wcscmp(args, L"--self-test") == 0;
    const wchar_t* class_name = L"UltraSkinCatalogViewer";
    WNDCLASSW wc{};
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = class_name;
    if (!RegisterClassW(&wc)) return 1;

    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT size{0, 0, 780, 640};
    AdjustWindowRect(&size, style, FALSE);
    const HWND window = CreateWindowW(class_name, L"Ultra - Catalogo de Skins", style,
        CW_USEDEFAULT, CW_USEDEFAULT, size.right - size.left, size.bottom - size.top,
        nullptr, nullptr, instance, nullptr);
    const int result = window ? run(window, show, self_test) : 1;
    if (window && IsWindow(window)) DestroyWindow(window);
    UnregisterClassW(class_name, instance);
    if (result && !self_test)
        MessageBoxW(nullptr, L"Falha ao abrir o catalogo visual.", L"Ultra", MB_OK | MB_ICONERROR);
    return result;
}
