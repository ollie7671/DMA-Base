#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "runtime.hpp"
#include "ui/ui.hpp"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_dx11.h"

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <d3d11.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Microsoft::WRL::ComPtr;
using Texture = ComPtr<ID3D11ShaderResourceView>;
using Clock = std::chrono::steady_clock;
constexpr float width = 1060.f, height = 666.f;

void check(HRESULT result, const char *step) {
    if (FAILED(result)) {
        char message[256];
        std::snprintf(message, sizeof message, "%s (0x%08lX)", step, static_cast<unsigned long>(result));
        throw std::runtime_error(message);
    }
}

struct Surface {
    goji::Host ui;
    bool resized = false, popup = false, fullscreen = false;
    std::wstring output;

    void place(HWND hwnd, HMONITOR monitor, float dpi, bool wantFullscreen, const RECT *suggested = nullptr) {
        MONITORINFO info{};
        info.cbSize = sizeof info;
        if (!GetMonitorInfoW(monitor, &info)) return;
        if (wantFullscreen && output.empty()) {
            const RECT &r = info.rcMonitor;
            const int w = r.right - r.left, h = r.bottom - r.top;
            ui.scale = std::min(1.f, std::min(w / width, h / height));
            SetWindowPos(hwnd, nullptr, r.left, r.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            if (!SetWindowRgn(hwnd, nullptr, TRUE)) DeleteObject(CreateRectRgn(0, 0, 1, 1));
            return;
        }
        const RECT &r = info.rcWork;
        const int availableW = r.right - r.left, availableH = r.bottom - r.top;
        // Render exports at design resolution even on a small display.
        ui.scale = output.empty() ? std::min({dpi, availableW / width, availableH / height}) : 1.f;
        const int w = std::lround(ui.scale * width), h = std::lround(ui.scale * height);
        const int x = suggested ? std::clamp(suggested->left, r.left, std::max(r.left, r.right - w))
                                : r.left + (availableW - w) / 2;
        const int y = suggested ? std::clamp(suggested->top, r.top, std::max(r.top, r.bottom - h))
                                : r.top + (availableH - h) / 2;
        SetWindowPos(hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
        const int round = std::lround(28 * ui.scale);
        HRGN region = CreateRoundRectRgn(0, 0, w + 1, h + 1, round, round);
        if (region && !SetWindowRgn(hwnd, region, TRUE)) DeleteObject(region);
    }
};

LRESULT CALLBACK dispatch(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto *s = reinterpret_cast<Surface *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 1;
    if (s) {
        switch (msg) {
        case WM_NCHITTEST: {
            if (s->fullscreen || !s->output.empty()) break;
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd, &pt);
            const float x = pt.x / s->ui.scale, y = pt.y / s->ui.scale;
            if (x >= 80 && x < 395 && y >= 0 && y < 72 && !s->popup) return HTCAPTION;
            break;
        }
        case WM_DPICHANGED: {
            if (!s->fullscreen) {
                const auto *region = reinterpret_cast<const RECT *>(lp);
                s->place(hwnd, MonitorFromRect(region, MONITOR_DEFAULTTONEAREST), LOWORD(wp) / 96.f, false, region);
            }
            return 0;
        }
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) s->resized = true;
            return 0;
        case WM_CLOSE:
            s->ui.close = true;
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

struct Graphics {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<IWICImagingFactory> wic;
    Texture blue, pink;

    explicit Graphics(HWND hwnd) {
        DXGI_SWAP_CHAIN_DESC swap{};
        swap.BufferCount = 2;
        swap.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swap.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swap.OutputWindow = hwnd;
        swap.SampleDesc.Count = 1;
        swap.Windowed = TRUE;
        swap.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        auto create = [&](D3D_DRIVER_TYPE type) {
            return D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                                                 &swap, chain.ReleaseAndGetAddressOf(),
                                                 device.ReleaseAndGetAddressOf(), nullptr,
                                                 context.ReleaseAndGetAddressOf());
        };
        if (FAILED(create(D3D_DRIVER_TYPE_HARDWARE)))
            check(create(D3D_DRIVER_TYPE_WARP), "Unable to initialize Direct3D 11");
        check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                               IID_PPV_ARGS(wic.GetAddressOf())),
              "Windows Imaging Component is unavailable");
    }

    ComPtr<ID3D11Texture2D> backbuffer() const {
        ComPtr<ID3D11Texture2D> buffer;
        check(chain->GetBuffer(0, IID_PPV_ARGS(buffer.GetAddressOf())), "Could not access draw surface");
        return buffer;
    }

    void resize() {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        target.Reset();
        check(chain->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0), "Could not resize the draw surface");
        check(device->CreateRenderTargetView(backbuffer().Get(), nullptr, target.GetAddressOf()),
              "Could not create the draw surface");
    }

    Texture texture(UINT w, UINT h, const BYTE *pixels) const {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w;
        desc.Height = h;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{pixels, w * 4, 0};
        ComPtr<ID3D11Texture2D> image;
        check(device->CreateTexture2D(&desc, &init, image.GetAddressOf()), "Could not load artwork");
        Texture view;
        check(device->CreateShaderResourceView(image.Get(), nullptr, view.GetAddressOf()),
              "Could not display artwork");
        return view;
    }

    void artwork(goji::Host &ui) {
        ComPtr<IWICBitmapDecoder> decoder;
        check(wic->CreateDecoderFromFilename(L"assets\\kaiju.png", nullptr, GENERIC_READ,
                                             WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf()),
              "Could not open assets/kaiju.png. Extract the entire folder before launching.");
        ComPtr<IWICBitmapFrameDecode> frame;
        check(decoder->GetFrame(0, frame.GetAddressOf()), "Cannot open the artwork");
        ComPtr<IWICFormatConverter> rgba;
        check(wic->CreateFormatConverter(rgba.GetAddressOf()), "Could not initialize image conversion");
        UINT w = 0, h = 0;
        check(frame->GetSize(&w, &h), "Cannot get artwork size");
        if (!w || !h || w > 8192 || h > 8192) throw std::runtime_error("Invalid artwork size");
        // Filter the fine ink lines before they reach the non-mipmapped UI sampler.
        ComPtr<IWICBitmapSource> source = frame;
        const UINT displayWidth = static_cast<UINT>(std::ceil(460 * ui.scale));
        if (w > displayWidth) {
            h = std::max(1u, UINT(std::lround(double(h) * displayWidth / w)));
            w = displayWidth;
            ComPtr<IWICBitmapScaler> scaler;
            check(wic->CreateBitmapScaler(scaler.GetAddressOf()), "Unable to prepare artwork");
            check(scaler->Initialize(frame.Get(), w, h, WICBitmapInterpolationModeFant),
                  "Unable to scale artwork");
            source = scaler;
        }
        check(rgba->Initialize(source.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0,
                               WICBitmapPaletteTypeCustom),
              "Cannot convert the artwork");
        std::vector<BYTE> pixels(w * h * 4);
        check(rgba->CopyPixels(nullptr, w * 4, UINT(pixels.size()), pixels.data()),
              "Failed to decode the artwork");
        blue = texture(w, h, pixels.data());

        // Re-hue the blue ink only. Preserve the neutral ink and the original contrast.
        for (size_t i = 0; i < pixels.size(); i += 4) {
            const int r = pixels[i], g = pixels[i + 1], b = pixels[i + 2];
            if (r >= g || r >= b) continue;
            const int intensity = std::max(g, b) - r;
            pixels[i] = BYTE(r + intensity);
            pixels[i + 1] = BYTE(r + intensity * 19 / 100);
            pixels[i + 2] = BYTE(r + intensity * 67 / 100);
        }
        pink = texture(w, h, pixels.data());
        ui.art = reinterpret_cast<ImTextureID>(blue.Get());
        ui.pinkArt = reinterpret_cast<ImTextureID>(pink.Get());
        ui.artAspect = float(w) / h;
    }

    // ref native ESP icon pack: assets\esp_icons\<name>.png -> DX11 textures for the overlay
    // (loot category icons, AI type icons; missing folder = text badges / dot markers as before).
    std::vector<Texture> espIcons;
    void esp_icons() {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path dir = fs::path("assets") / "esp_icons";
        if (!fs::is_directory(dir, ec)) return;
        for (const auto &entry : fs::directory_iterator(dir, ec)) {
            if (entry.path().extension() != ".png") continue;
            ComPtr<IWICBitmapDecoder> decoder;
            if (FAILED(wic->CreateDecoderFromFilename(entry.path().c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf()))) continue;
            ComPtr<IWICBitmapFrameDecode> frame;
            if (FAILED(decoder->GetFrame(0, frame.GetAddressOf()))) continue;
            ComPtr<IWICFormatConverter> rgba;
            if (FAILED(wic->CreateFormatConverter(rgba.GetAddressOf()))) continue;
            UINT w = 0, h = 0;
            if (FAILED(frame->GetSize(&w, &h)) || !w || !h || w > 512 || h > 512) continue;
            if (FAILED(rgba->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) continue;
            std::vector<BYTE> pixels(std::size_t(w) * h * 4);
            if (FAILED(rgba->CopyPixels(nullptr, w * 4, UINT(pixels.size()), pixels.data()))) continue;
            try { espIcons.push_back(texture(w, h, pixels.data())); } catch (...) { continue; }
            goji_app::set_esp_icon(entry.path().stem().string().c_str(), reinterpret_cast<ImTextureID>(espIcons.back().Get()));
        }
    }

    // Read only this application's own backbuffer, before the swap chain presents it.
    void exportPng(const std::wstring &path) const {
        auto back = backbuffer();
        D3D11_TEXTURE2D_DESC desc{};
        back->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.BindFlags = 0;
        desc.MiscFlags = 0;
        ComPtr<ID3D11Texture2D> staging;
        check(device->CreateTexture2D(&desc, nullptr, staging.GetAddressOf()), "PNG staging failed");
        context->CopyResource(staging.Get(), back.Get());
        const UINT w = desc.Width, h = desc.Height, pitch = w * 4;
        std::vector<BYTE> bgra(pitch * h);
        D3D11_MAPPED_SUBRESOURCE map{};
        check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map), "PNG readback failed");
        for (UINT y = 0; y < h; ++y) {
            const auto *src = static_cast<const BYTE *>(map.pData) + y * map.RowPitch;
            auto *dst = bgra.data() + y * pitch;
            for (UINT x = 0; x < pitch; x += 4) {
                dst[x] = src[x + 2];
                dst[x + 1] = src[x + 1];
                dst[x + 2] = src[x];
                dst[x + 3] = 255;
            }
        }
        context->Unmap(staging.Get(), 0);

        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        check(wic->CreateStream(stream.GetAddressOf()), "PNG stream failed");
        check(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE), "Cannot open PNG output");
        check(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf()), "No PNG encoder");
        check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "PNG encoder failed");
        check(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr), "Cannot create PNG frame");
        check(frame->Initialize(nullptr), "Cannot initialize PNG frame");
        check(frame->SetSize(w, h), "Invalid PNG resolution");
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        check(frame->SetPixelFormat(&format), "Invalid PNG format");
        if (format != GUID_WICPixelFormat32bppBGRA) throw std::runtime_error("PNG encoder needs BGRA");
        check(frame->WritePixels(h, pitch, UINT(bgra.size()), bgra.data()), "Cannot write PNG");
        check(frame->Commit(), "Cannot write PNG frame");
        check(encoder->Commit(), "Cannot save PNG");
    }
};

std::filesystem::path config_root() {
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) {
        std::filesystem::path root(path);
        CoTaskMemFree(path);
        return root / L"DMA-Base";
    }
    throw std::runtime_error("Cannot locate LocalAppData for settings");
}

bool process_focused() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
class Keys {
    std::array<bool, 256> down_{}, edges_{};
public:
    std::array<bool, 256> poll(bool allow) {
        std::array<bool, 256> pressed{};
        for (int k = 0; k < 256; ++k) {
            bool d = (GetAsyncKeyState(k) & 0x8000) != 0;
            edges_[k] = d && !down_[k]; // physical press edge (keys and mouse buttons, any focus)
            pressed[k] = allow && edges_[k];
            down_[k] = d;
        }
        return pressed;
    }
    const std::array<bool, 256> &down() const { return down_; }
    const std::array<bool, 256> &edges() const { return edges_; }
};

std::string narrow(const wchar_t *s) {
    if (!s || !*s) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<std::size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s, -1, out.data(), n, nullptr, nullptr);
    return out;
}

struct Options {
    bool preview = false, demo = true, inspect = false, profile_given = false;
    std::filesystem::path profile_path;
    std::string process, module, runtime_dir;
};

// Locate a MemProcFS runtime folder (the one holding vmm.dll / leechcore.dll) so the plain
// GojiWare.exe launch can connect to the FPGA card without command-line arguments.
std::filesystem::path find_memprocfs_dir() {
    auto ok = [](const std::filesystem::path &d) {
        std::error_code ec;
        return !d.empty() && std::filesystem::exists(d / "vmm.dll", ec) &&
               std::filesystem::exists(d / "leechcore.dll", ec);
    };
    for (const char *env : {"MARATHON_MEMPROFS", "GOJI_MEMPROFS"})
        if (const char *v = std::getenv(env)) {
            std::filesystem::path p(v);
            if (ok(p)) return p;
        }
    wchar_t exe[32768];
    const DWORD n = GetModuleFileNameW(nullptr, exe, 32768);
    std::filesystem::path exe_dir;
    if (n && n < 32768) exe_dir = std::filesystem::path(exe).parent_path();
    std::vector<std::filesystem::path> cands;
    if (!exe_dir.empty()) {
        cands.push_back(exe_dir);
        cands.push_back(exe_dir / "MemProcFS");
        cands.push_back(exe_dir.parent_path() / "MemProcFS_files_and_binaries-win_x64-latest");
    }
    std::error_code ec;
    const std::filesystem::path home = std::getenv("USERPROFILE") ? std::filesystem::path(std::getenv("USERPROFILE")) : std::filesystem::path();
    long long scanned = 0;
    std::string scan_err;
    if (!home.empty()) {
        const auto downloads = home / "Downloads";
        if (std::filesystem::exists(downloads, ec)) {
            try {
                std::error_code iec;
                for (const auto &e : std::filesystem::directory_iterator(downloads, iec)) {
                    ++scanned;
                    try {
                        // Wide filename: narrow .string() throws on non-ANSI names elsewhere in Downloads
                        // ("No mapping for the Unicode character exists in the target multi-byte code page").
                        const auto name = e.path().filename().wstring();
                        std::error_code dec;
                        if (e.is_directory(dec) && name.rfind(L"MemProcFS", 0) == 0) cands.push_back(e.path());
                    } catch (...) {
                    }
                }
                if (iec) scan_err = iec.message();
            } catch (const std::exception &ex) {
                scan_err = ex.what();
            } catch (...) {
                scan_err = "unknown";
            }
        }
    }
    std::string dbg;
    for (const auto &c : cands) {
        const bool o = ok(c);
        dbg += " cand=" + c.u8string() + (o ? " OK" : " no");
    }
    if (const char *tmp = std::getenv("TEMP"); tmp) {
        std::string lp = std::string(tmp) + "\\goji-findmp.txt";
        if (FILE *f = nullptr; fopen_s(&f, lp.c_str(), "w") == 0 && f) {
            std::fprintf(f, "home=%s downloads_exists=%d scanned=%lld scan_err=%s candidates=%zu%s\n", home.u8string().c_str(),
                         int(std::filesystem::exists(home / "Downloads", ec)), scanned, scan_err.c_str(), cands.size(), dbg.c_str());
            std::fclose(f);
        }
    }
    for (const auto &c : cands)
        if (ok(c)) return c;
    return {};
}

Options parse_options(Surface &s) {
    Options o;
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) throw std::runtime_error("Cannot read command line");
    const bool no_args = argc <= 1;
    auto arg = [&](int i) { return i < argc && argv[i] ? std::wstring(argv[i]) : std::wstring(); };
    try {
        for (int i = 1; i < argc; ++i) {
            const std::wstring a = arg(i);
            if (a == L"--capture") {
                if (i + 1 >= argc) throw std::runtime_error("--capture requires an output PNG path");
                wchar_t path[32768];
                const DWORD cap = sizeof path / sizeof *path;
                const DWORD size = GetFullPathNameW(argv[i + 1], cap, path, nullptr);
                if (!size || size >= cap) throw std::runtime_error("Invalid capture path");
                s.output = path;
                if (i + 2 < argc) s.ui.startPage = std::clamp(int(std::wcstol(argv[i + 2], nullptr, 10)), 0, 8);
                if (i + 3 < argc) s.ui.startPink = !std::wcscmp(argv[i + 3], L"pink");
                if (i + 4 < argc) s.ui.startTab = std::clamp(int(std::wcstol(argv[i + 4], nullptr, 10)), 0, 5);
                if (i + 5 < argc) s.ui.startScroll = std::clamp(float(std::wcstod(argv[i + 5], nullptr)), 0.f, 4000.f);
                break;
            } else if (a == L"--preview") {
                o.preview = true;
                o.demo = true;
                if (i + 1 < argc && argv[i + 1][0] != L'-') {
                    o.profile_path = argv[++i];
                    o.profile_given = true;
                }
            } else if (a == L"--demo") {
                o.demo = true;
                o.preview = false;
                if (i + 1 < argc && argv[i + 1][0] != L'-') {
                    o.profile_path = argv[++i];
                    o.profile_given = true;
                }
            } else if (a == L"--live") {
                if (i + 2 >= argc)
                    throw std::runtime_error("Usage: GojiWare --live profile.json MemProcFS-folder");
                o.demo = false;
                o.preview = false;
                o.profile_path = argv[i + 1];
                o.profile_given = true;
                o.runtime_dir = narrow(argv[i + 2]);
                i += 2;
            } else if (a == L"--inspect") {
                if (i + 3 >= argc)
                    throw std::runtime_error("Usage: GojiWare --inspect PROCESS.exe MODULE.exe MemProcFS-folder");
                o.demo = false;
                o.preview = false;
                o.inspect = true;
                o.process = narrow(argv[i + 1]);
                o.module = narrow(argv[i + 2]);
                o.runtime_dir = narrow(argv[i + 3]);
                i += 3;
            } else {
                throw std::runtime_error("Unknown argument: " + narrow(a.c_str()));
            }
        }
    } catch (...) {
        LocalFree(argv);
        throw;
    }
    LocalFree(argv);
    if (!s.output.empty()) o.preview = true; // capture renders the preview fixtures, like --preview
    wchar_t path[32768];
    constexpr DWORD cap = sizeof path / sizeof *path;
    const DWORD size = GetModuleFileNameW(nullptr, path, cap);
    if (!size || size >= cap) throw std::runtime_error("Unable to find executable");
    auto *file = std::wcsrchr(path, L'\\');
    if (file) file[1] = L'\0';
    if (!SetCurrentDirectoryW(path)) throw std::runtime_error("Unable to open application folder");
    // Plain double-click / no arguments: default to the live FPGA/MemProcFS connection (the
    // synthetic fixture demo was the old default).  --demo / --preview still start the demo.
    if (no_args) {
        std::error_code ec;
        std::filesystem::path prof = "profiles\\marathon-camera-test.json";
        if (!std::filesystem::exists(prof, ec)) prof = "profiles\\marathon.template.json";
        const auto mp = find_memprocfs_dir();
        const bool prof_ok = std::filesystem::exists(prof, ec);
        if (prof_ok && !mp.empty()) {
            o.demo = false;
            o.preview = false;
            o.profile_path = prof;
            o.profile_given = true;
            o.runtime_dir = mp.u8string();
        }
        // Launch diagnostics: why the no-argument launch chose live or demo.
        {
            const char *tmp = std::getenv("TEMP");
            std::string lp = std::string(tmp ? tmp : ".") + "\\goji-launch.txt";
            if (FILE *f = nullptr; fopen_s(&f, lp.c_str(), "w") == 0 && f) {
                std::fprintf(f, "no_args=%d prof_ok=%d prof=%s mp=%s demo=%d cwd=%s\n", int(no_args), int(prof_ok),
                             prof.u8string().c_str(), mp.u8string().c_str(), int(o.demo),
                             std::filesystem::current_path(ec).u8string().c_str());
                std::fclose(f);
            }
        }
    }
    return o;
}

baseline::Profile builtin_demo_profile() {
    baseline::Profile p;
    p.process = "FixtureHost.exe";
    p.module = "FixtureHost.exe";
    p.build = "synthetic-v1";
    p.source = "built-in synthetic fixture";
    p.adapter = "flat-records-v1";
    p.ready = true;
    p.fixture = true;
    p.root_rva = 0x100;
    p.array_data = 0;
    p.array_count = 8;
    p.matrix = 0x20;
    p.stride = 0x20;
    p.position = 0;
    p.health = 0x18;
    p.max_entities = 512;
    p.head_height = 1.8;
    return p;
}

void run(HWND hwnd, Surface &surface, const Options &opts) {
    const bool capture = !surface.output.empty();
    baseline::Profile profile;
    if (opts.inspect) {
        profile.process = opts.process;
        profile.module = opts.module;
        profile.build = "inspection-only";
        profile.source = "inspection-only";
        profile.adapter = "inspection-only";
        profile.ready = false;
    } else if (opts.profile_path.empty() && opts.demo) {
        profile = builtin_demo_profile();
    } else if (!std::filesystem::exists(opts.profile_path) && opts.demo && !opts.profile_given) {
        profile = builtin_demo_profile();
    } else {
        profile = baseline::load_profile(opts.profile_path.u8string());
    }

    goji_app::Runtime runtime(config_root(), std::move(profile), opts.demo, opts.inspect, opts.preview,
                              opts.runtime_dir);
    if (!capture) {
        try {
            const auto names = runtime.presets.list();
            if (std::find(names.begin(), names.end(), "default") != names.end())
                runtime.profiles[0].settings = runtime.presets.load("default");
        } catch (const std::exception &) {
            // A corrupt saved default must not stop the application from launching.
        }
    }
    surface.ui.runtime = &runtime;
    auto &ui = surface.ui;
    goji::State state(ui, &runtime);
    // Capture shots render the preview fixtures with the aim lab held active so the reticle
    // preview, prediction marker and ABCurves visualizer stream real shaped ticks.
    if (capture) state.cfg().aim.aim.enabled = true;
    int last_profile = state.profile;
    bool placement_done = false;
    surface.fullscreen = false;

    try {
        runtime.start_acquisition();
        if (capture)
            for (int i = 0; i < 200 && !runtime.snapshot; ++i) {
                runtime.poll_acquisition();
                if (!runtime.snapshot) Sleep(5);
            }
    } catch (const std::exception &e) {
        runtime.notice = e.what();
    }

    Graphics gpu(hwnd);
    gpu.artwork(ui);
    gpu.esp_icons();
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    std::string ini_path = (runtime.root / "layout.ini").string();
    io.IniFilename = capture ? nullptr : ini_path.c_str();
    io.LogFilename = nullptr;
    goji::loadFonts();
    if (!ImGui_ImplWin32_Init(hwnd) || !ImGui_ImplDX11_Init(gpu.device.Get(), gpu.context.Get()))
        throw std::runtime_error("Could not initialize Dear ImGui");

    if (!capture) ShowWindow(hwnd, SW_SHOWNORMAL);
    Keys keys;
    auto last_frame = Clock::now();
    int frames = 0;
    while (!ui.close) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) ui.close = true;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (ui.close) break;
        if (IsIconic(hwnd)) {
            WaitMessage();
            continue;
        }
        const auto frame_start = Clock::now();
        double frame_ms = capture ? 1000.0 / 30.0
                                  : std::clamp(std::chrono::duration<double, std::milli>(frame_start - last_frame).count(),
                                               0.0, 250.0);
        last_frame = frame_start;
        ui.frame_ms = frame_ms;
        runtime.frame_ms[runtime.frame_index++ % runtime.frame_ms.size()] = static_cast<float>(frame_ms);
        runtime.window_focused = !capture && process_focused();
        ui.window_focused = runtime.window_focused;

        auto &prof = state.cfg();
        std::array<bool, 256> pressed{};
        if (!capture) {
            pressed = keys.poll(runtime.window_focused && !io.WantTextInput);
            // Custom key bind: captures the next real key press OR mouse button (VK_LBUTTON ...) as a VK code.
            runtime.poll_key_capture(keys.edges());
            if (prof.settings.menu_key >= 0 && prof.settings.menu_key < 256 && pressed[prof.settings.menu_key]) {
                runtime.menu_visible = !runtime.menu_visible;
                if (!runtime.menu_visible) state.expanded = false;
            }
            if (prof.settings.fullscreen_key >= 0 && prof.settings.fullscreen_key < 256 &&
                pressed[prof.settings.fullscreen_key])
                prof.settings.fullscreen = !prof.settings.fullscreen;
            if (prof.settings.esp_key >= 0 && prof.settings.esp_key < 256 && pressed[prof.settings.esp_key])
                runtime.show_entities = !runtime.show_entities;
        } else {
            keys.poll(false);
        }
        // Activation state for the aim controller: physical down state + press edges (keys and main-PC
        // mouse buttons) from the global poll, so e.g. "Local key = Mouse 1" fires the aimbot on a click.
        auto key_down = keys.down();
        auto key_edges = keys.edges();
        if (capture) {
            const int k = std::clamp(prof.aim.key, 0, 255);
            key_down[k] = true;
            key_edges = key_down;
        }

        if (!placement_done || runtime.place_monitor || state.profile != last_profile ||
            prof.settings.fullscreen != surface.fullscreen) {
            if (runtime.place_monitor) runtime.ensure_monitor(prof);
            HMONITOR mon = nullptr;
            for (const auto &m : runtime.monitors)
                if (m.device == prof.settings.monitor_device) {
                    mon = MonitorFromRect(&m.area, MONITOR_DEFAULTTONEAREST);
                    break;
                }
            if (!mon)
                for (const auto &m : runtime.monitors)
                    if (m.primary) {
                        mon = MonitorFromRect(&m.area, MONITOR_DEFAULTTONEAREST);
                        break;
                    }
            if (!mon) mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
            surface.place(hwnd, mon, ImGui_ImplWin32_GetDpiScaleForMonitor(mon), prof.settings.fullscreen);
            surface.fullscreen = prof.settings.fullscreen;
            runtime.place_monitor = false;
            placement_done = true;
            last_profile = state.profile;
        }

        if (runtime.diagnostics.replay) {
            try {
                runtime.diagnostics.replay->advance(frame_ms, runtime.diagnostics.speed);
            } catch (const std::exception &e) {
                runtime.notice = e.what();
            }
            runtime.snapshot =
                std::make_shared<baseline::Snapshot>(runtime.diagnostics.replay->display_snapshot());
        } else {
            runtime.poll_acquisition();
        }
        runtime.guided_panel.save(runtime.acquisition.guided);
        const bool running = runtime.acquisition.running();
        const bool live_connected = running && !runtime.demo && !runtime.diagnostics.replay;
        runtime.camera_check.tick(runtime.acquisition.camera_inspections, live_connected);
        runtime.diagnostics.collect(runtime.snapshot, runtime.acquisition.inspections.latest());

        if (surface.resized || !gpu.target) {
            gpu.resize();
            surface.resized = false;
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        io.DeltaTime = static_cast<float>(frame_ms / 1000.0);
        ImGui::NewFrame();
        if (io.DisplaySize.x > 1.f && io.DisplaySize.y > 1.f)
            runtime.acquisition.display_aspect.store(static_cast<double>(io.DisplaySize.x) / static_cast<double>(io.DisplaySize.y));
        // Aim runs every frame (not only on the lab page) so the live aimbot and the fuser overlay keep ticking.
        runtime.tick_aim(frame_ms, state.profile, runtime.window_focused || capture, !io.WantTextInput, key_down, key_edges);

        auto *bg = ImGui::GetBackgroundDrawList();
        const auto &settings = state.cfg().settings;
        if (surface.fullscreen || !runtime.menu_visible)
            bg->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(0, 0, 0, 255));
        // Aimbot FOV circles on the overlay/fuser display: the live controller measures targets
        // in the camera frame with focal = width/2 * p00 and accepts angle <= acquire_deg
        // (scene_from_snapshot / Controller::step), so the cone is a screen-centred circle of
        // radius (width/2) * p00 * tan(cone).  Acquire cone solid, release cone faint.
        if (runtime.snapshot && runtime.snapshot->world_ready) {
            const auto &aim = state.cfg().aim;
            const auto &m = runtime.snapshot->view_projection.m;
            const double p00 = std::sqrt(double(m[0]) * m[0] + double(m[1]) * m[1] + double(m[2]) * m[2]);
            if (aim.fov_circle && p00 > 0.05 && std::isfinite(p00)) {
                constexpr double kDeg = 3.14159265358979323846 / 180.0;
                const double half = double(io.DisplaySize.x) * 0.5;
                const double r_acq = half * p00 * std::tan(std::clamp(aim.aim.acquire_deg, 0.1, 60.0) * kDeg);
                const double r_rel = half * p00 *
                                     std::tan(std::clamp(aim.aim.release_deg, aim.aim.acquire_deg, 60.0) * kDeg);
                if (r_acq > 1.0 && r_acq < 20000.0) {
                    const ImVec2 c(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
                    const ImU32 col = state.cfg().settings.evolved ? IM_COL32(255, 94, 172, 255)
                                                                   : IM_COL32(58, 199, 255, 255);
                    const ImU32 rgb = col & 0x00FFFFFFu;
                    if (r_rel > r_acq + 1.0 && r_rel < 20000.0)
                        bg->AddCircle(c, static_cast<float>(r_rel), rgb | (70u << 24), 96, 1.0f);
                    bg->AddCircle(c, static_cast<float>(r_acq), rgb | (200u << 24), 96, 1.5f);
                }
            }
        }
        // ref combat hides: only copy the visuals settings (which owns the loot catalogue vectors) when
        // the combat (aim) key is held and a hide is configured; otherwise use the live settings directly.
        const baseline::visuals::Settings &cur_vis = state.cfg().visuals;
        baseline::visuals::Settings vis_copy;
        const baseline::visuals::Settings *vp = &cur_vis;
        {
            const int combat_key = std::clamp(prof.aim.key, 0, 255);
            if (key_down[combat_key] && (cur_vis.combat_hide_players || cur_vis.combat_hide_team || cur_vis.combat_hide_ai || cur_vis.combat_hide_loot || cur_vis.combat_hide_radar)) {
                vis_copy = cur_vis;
                if (vis_copy.combat_hide_players) vis_copy.players.enabled = false;
                if (vis_copy.combat_hide_team) vis_copy.team.enabled = false;
                if (vis_copy.combat_hide_ai) vis_copy.ai.enabled = false;
                if (vis_copy.combat_hide_loot) vis_copy.loot_style.enabled = false;
                if (vis_copy.combat_hide_radar) vis_copy.radar = false;
                vp = &vis_copy;
            }
        }
        // ref esp_behind_ui=true: ESP on the background list (behind the menu); false: foreground list.
        ImDrawList *esp_dl = vp->esp_behind_ui ? bg : ImGui::GetForegroundDrawList();
        if (runtime.show_entities && runtime.snapshot)
            goji_app::draw_entities(esp_dl, runtime.snapshot.get(), settings, vp, true, {0, 0},
                                    io.DisplaySize, 1.f);
        if (runtime.show_entities && runtime.snapshot && cur_vis.player_list)
            goji_app::draw_player_list(esp_dl, runtime.snapshot.get(), settings, vp,
                                       {16.f, 44.f}, 1.f);
        if (!runtime.menu_visible && !capture)
            bg->AddText(ImGui::GetFont(), 15.f * ui.scale, {16.f * ui.scale, 14.f * ui.scale},
                        IM_COL32(255, 255, 255, 210),
                        "Insert: menu  |  F11: fullscreen  |  F8: entities");
        // ref performance widget (dmaperf_* / performance_widget): live render/data HUD overlay.
        if (prof.settings.perf_widget && !capture) {
            const double fps = frame_ms > 0.01 ? 1000.0 / frame_ms : 0.0;
            const auto psnap = runtime.snapshot;
            char l1[96], l2[96];
            std::snprintf(l1, sizeof(l1), "render %.0f Hz | frame %.1f ms", fps, frame_ms);
            std::snprintf(l2, sizeof(l2), "data %.1f ms | entities %zu | draw %.1f ms", psnap ? psnap->sample_ms : 0.0,
                          psnap ? psnap->entities.size() : std::size_t{0}, runtime.draw_ms);
            const float wsc = std::clamp(prof.settings.perf_widget_scale, 0.4f, 2.f);
            const float wfs = 15.f * wsc * ui.scale;
            ImFont *wf = ImGui::GetFont();
            const ImVec2 t1 = wf->CalcTextSizeA(wfs, FLT_MAX, 0.f, l1);
            const ImVec2 t2 = wf->CalcTextSizeA(wfs, FLT_MAX, 0.f, l2);
            const float bw = std::max(t1.x, t2.x) + 18.f * wsc, bh = t1.y + t2.y + 14.f * wsc;
            float wx = 12.f, wy = 12.f;
            const int wpos = std::clamp(prof.settings.perf_widget_pos, 0, 3);
            if (wpos == 1 || wpos == 3) wx = io.DisplaySize.x - bw - 12.f;
            if (wpos == 2 || wpos == 3) wy = io.DisplaySize.y - bh - 12.f;
            if (prof.settings.perf_widget_bg) bg->AddRectFilled({wx, wy}, {wx + bw, wy + bh}, IM_COL32(10, 14, 20, 185), 6.f);
            bg->AddText(wf, wfs, {wx + 9.f * wsc, wy + 6.f * wsc}, IM_COL32(230, 240, 250, 235), l1);
            bg->AddText(wf, wfs, {wx + 9.f * wsc, wy + 7.f * wsc + t1.y}, IM_COL32(160, 200, 220, 220), l2);
        }
        // ref hide_mouse (enabled=false, delay=3 s): blank the cursor when the menu is open and the
        // mouse has not moved for hide_mouse_delay seconds; restored on the next movement.
        if (!capture) {
            static ImVec2 last_mouse{-1e9f, -1e9f};
            static double last_mouse_move = 0.0;
            const double now_s = std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
            if (io.MousePos.x != last_mouse.x || io.MousePos.y != last_mouse.y) { last_mouse = io.MousePos; last_mouse_move = now_s; }
            const bool cursor_hidden = runtime.menu_visible && prof.settings.hide_mouse_enabled &&
                                       (now_s - last_mouse_move) >= std::clamp(prof.settings.hide_mouse_delay, 0, 60);
            SetCursor(cursor_hidden ? nullptr : LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
        }
        // ref hide_ui_out_of_game: hide the GojiWare menu while the game process is not connected.
        const bool ui_out_of_game = prof.settings.hide_ui_out_of_game && !runtime.demo &&
                                    (!runtime.snapshot || !runtime.snapshot->process_connected);
        if (runtime.menu_visible && !ui_out_of_game) goji::draw(ui, state);
        runtime.guided_panel.prompt(runtime.acquisition.guided);
        runtime.diagnostics.inspector(runtime.acquisition.inspections, running && !runtime.diagnostics.replay);
        if (runtime.diagnostics.recording_panel(runtime.source_label())) runtime.stop_acquisition();
        runtime.camera_check.panel(runtime.acquisition.camera_inspections, live_connected);
        runtime.camera_check.overlay(ImGui::GetMainViewport());
        runtime.guided_panel.panel(runtime.acquisition.guided, runtime.diagnostics.candidates,
                                   running && runtime.demo && !runtime.diagnostics.replay, runtime.demo,
                                   runtime.game_profile.process, runtime.game_profile.module);
        surface.popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);

        const auto draw_start = Clock::now();
        ImGui::Render();
        const float bgc[] = {0.04f, 0.05f, 0.07f, 1.f};
        gpu.context->OMSetRenderTargets(1, gpu.target.GetAddressOf(), nullptr);
        gpu.context->ClearRenderTargetView(gpu.target.Get(), bgc);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        runtime.draw_ms = std::chrono::duration<double, std::milli>(Clock::now() - draw_start).count();

        if (capture) {
            if (++frames == 18) {
                gpu.exportPng(surface.output);
                break;
            }
        } else {
            const auto present_start = Clock::now();
            const HRESULT hr = gpu.chain->Present(state.cfg().settings.vsync ? 1 : 0, 0);
            check(hr, "Could not present window");
            runtime.present_ms = std::chrono::duration<double, std::milli>(Clock::now() - present_start).count();
            if (hr == DXGI_STATUS_OCCLUDED) Sleep(80);
            // ref fps_cap_enabled / fps_cap (ref default 248, range up to 360): the cap is applied only
            // when enabled; disabled lets the present call pace the loop.
            if (state.cfg().settings.fps_cap_enabled) {
                const double target_ms = 1000.0 / std::clamp(state.cfg().settings.fps_limit, 30, 360);
                const double spent = std::chrono::duration<double, std::milli>(Clock::now() - frame_start).count();
                if (spent < target_ms) Sleep(static_cast<DWORD>(std::min(50.0, target_ms - spent)));
            }
            if (ui.minimize) {
                ui.minimize = false;
                ShowWindow(hwnd, SW_MINIMIZE);
            }
        }
    }
    runtime.stop_acquisition();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
}
} // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    Surface surface;
    HWND hwnd = nullptr;
    int result = 0;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    try {
        Options opts = parse_options(surface);
        check(com, "COM initialization failed");
        ImGui_ImplWin32_EnableDpiAwareness();
        HICON icon = static_cast<HICON>(
            LoadImageW(nullptr, L"assets\\goji.ico", IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE));
        if (!icon) icon = LoadIconW(instance, MAKEINTRESOURCEW(101));
        WNDCLASSW wc{};
        wc.hInstance = instance;
        wc.hIcon = icon;
        wc.lpfnWndProc = dispatch;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"GojiWarePreview";
        if (!RegisterClassW(&wc)) throw std::runtime_error("Could not register preview");
        const auto monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
        hwnd = CreateWindowExW(0, wc.lpszClassName, L"GojiWare", WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, 0, 0,
                               int(width), int(height), nullptr, nullptr, instance, &surface);
        if (!hwnd) throw std::runtime_error("Could not open preview");
        surface.place(hwnd, monitor, ImGui_ImplWin32_GetDpiScaleForMonitor(monitor), false);
        run(hwnd, surface, opts);
    } catch (const std::exception &e) {
        if (surface.output.empty())
            MessageBoxA(nullptr, e.what(), "GojiWare", MB_OK | MB_ICONERROR);
        else
            std::fprintf(stderr, "%s\n", e.what());
        result = 1;
    }
    if (hwnd) DestroyWindow(hwnd);
    if (SUCCEEDED(com)) CoUninitialize();
    return result;
}
