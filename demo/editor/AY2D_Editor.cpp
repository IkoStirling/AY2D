#ifndef UNICODE
#  define UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif

#include <Windows.h>
#include <commdlg.h>

#include "TilemapEditorSession.h"

#include <AYDevice/DeviceManager.h>
#include <AYRenderer.h>
#include <AYRenderer/RenderTypes.h>
#include <AYRenderer/UIRenderBackend.h>
#include <AYUI/DeviceInputBridge.h>
#include <AYUI/Theme.h>
#include <AYUI/UIKeyCode.h>
#include <AYUI/UIManager.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <utility>
#include <vector>

namespace {

constexpr int kWidth = 1360;
constexpr int kHeight = 800;

bool fileExists(const std::string& path)
{
    struct stat state {};
    return !path.empty() && ::stat(path.c_str(), &state) == 0;
}

std::string resolveChromePath()
{
    const std::vector<std::string> candidates = {
        "assets/ay2d_editor.ui.json",
        "AYRuntime/AY2D/demo/editor/assets/ay2d_editor.ui.json",
        "../AYRuntime/AY2D/demo/editor/assets/ay2d_editor.ui.json",
        "../../AYRuntime/AY2D/demo/editor/assets/ay2d_editor.ui.json",
    };
    for (const std::string& path : candidates) {
        if (fileExists(path)) return path;
    }
    return candidates.front();
}

std::string wideToUtf8(const wchar_t* text)
{
    if (text == nullptr || *text == L'\0') return {};
    const int count = ::WideCharToMultiByte(CP_UTF8, 0, text, -1,
                                             nullptr, 0, nullptr, nullptr);
    if (count <= 1) return {};
    std::string result(static_cast<size_t>(count - 1), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), count,
                          nullptr, nullptr);
    return result;
}

std::string showOpenDialog(HWND owner)
{
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter =
        L"AY2D Tilemap (*.aytilemap.json)\0*.aytilemap.json\0JSON (*.json)\0*.json\0All\0*.*\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!::GetOpenFileNameW(&dialog)) return {};
    return wideToUtf8(file);
}

std::string showSaveDialog(HWND owner)
{
    wchar_t file[MAX_PATH] = L"untitled.aytilemap.json";
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter =
        L"AY2D Tilemap (*.aytilemap.json)\0*.aytilemap.json\0JSON (*.json)\0*.json\0All\0*.*\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!::GetSaveFileNameW(&dialog)) return {};
    return wideToUtf8(file);
}

struct AppState {
    ayt::ui::UIManager* ui = nullptr;
    ayt::render::Renderer* renderer = nullptr;
    ayt::render::UIRenderBackend* uiBackend = nullptr;
    int clientWidth = kWidth;
    int clientHeight = kHeight;
    bool running = true;
};

void resizeApp(AppState& state, int width, int height)
{
    state.clientWidth = std::max(width, 32);
    state.clientHeight = std::max(height, 32);
    state.ui->setClientSize(static_cast<float>(state.clientWidth),
                            static_cast<float>(state.clientHeight));
    state.renderer->resize(static_cast<uint32_t>(state.clientWidth),
                           static_cast<uint32_t>(state.clientHeight));
    state.uiBackend->setFramebufferSize(
        static_cast<uint16_t>(state.clientWidth),
        static_cast<uint16_t>(state.clientHeight));
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    ayt::device::DeviceManager devices;
    ayt::device::DeviceConfig config{};
    config.window.title = "AY2D Tilemap Editor";
    config.window.width = kWidth;
    config.window.height = kHeight;
    if (!devices.initialize(config)) return 1;

    ayt::device::WindowManager& window = devices.window();
    HWND hwnd = static_cast<HWND>(window.getWindowHandle());
    if (hwnd == nullptr) {
        devices.shutdown();
        return 1;
    }

    ayt::render::Renderer renderer;
    ayt::render::InitDesc init{};
    init.windowHandle = hwnd;
    init.width = kWidth;
    init.height = kHeight;
    init.vsync = true;
    if (!renderer.initialize(init)) {
        devices.shutdown();
        return 1;
    }

    ayt::render::UIRenderBackend uiBackend;
    if (!uiBackend.initialize(renderer)) {
        renderer.shutdown();
        devices.shutdown();
        return 1;
    }
    uiBackend.setFramebufferSize(kWidth, kHeight);

    ayt::ui::UIManager ui;
    ui.initialize(&uiBackend);
    ayt::ui::ThemeManager::get().ensureDefaultThemes();
    ayt::ui::ThemeManager::get().setActiveTheme("dark");
    const std::string chromePath = resolveChromePath();
    if (!ui.loadLayout(chromePath)) {
        std::fprintf(stderr, "[AY2D_Editor] failed to load %s\n",
                     chromePath.c_str());
        ui.shutdown();
        uiBackend.shutdown();
        renderer.shutdown();
        devices.shutdown();
        return 1;
    }
    ui.setClientSize(kWidth, kHeight);

    ayt::ay2d::editor::TilemapEditorSession session;
    session.setOpenPathPicker([hwnd]() { return showOpenDialog(hwnd); });
    session.setSavePathPicker([hwnd]() { return showSaveDialog(hwnd); });
    session.setTitleUpdater([hwnd](const std::wstring& title) {
        ::SetWindowTextW(hwnd, title.c_str());
    });
    session.setDiscardConfirmation([hwnd]() {
        return ::MessageBoxW(
            hwnd,
            L"The tilemap has unsaved changes. Discard them?",
            L"AY2D Tilemap Editor",
            MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) == IDYES;
    });
    if (!session.attach(ui)) {
        ui.shutdown();
        uiBackend.shutdown();
        renderer.shutdown();
        devices.shutdown();
        return 1;
    }

    AppState state{&ui, &renderer, &uiBackend};
    window.setWindowCloseCallback([&state, &session]() {
        if (session.requestClose()) state.running = false;
    });
    window.setWindowResizeCallback([&state](int width, int height) {
        resizeApp(state, width, height);
    });
    window.setWindowFocusCallback([&ui, &session](bool focused) {
        if (focused) return;
        session.onKeyUp(ayt::ui::UIKey_Control);
        ui.onKeyUp(ayt::ui::UIKey_Shift);
        ui.onKeyUp(ayt::ui::UIKey_Control);
        ui.onKeyUp(ayt::ui::UIKey_Alt);
        ui.cancelDrag();
    });

    ayt::ui::DeviceInputBridge::Callbacks callbacks{};
    callbacks.onMouseMove = [&ui](float x, float y) {
        return ui.onMouseMove(x, y);
    };
    callbacks.onMouseLeave = [&ui]() { ui.onMouseLeave(); };
    callbacks.onMouseButton = [&ui](float x, float y, int button, bool down) {
        return down ? ui.onMouseButtonDown(x, y, button)
                    : ui.onMouseButtonUp(x, y, button);
    };
    callbacks.onMouseWheel = [&ui](float x, float y, float deltaY) {
        return ui.onMouseWheel(x, y, deltaY);
    };
    callbacks.onKey = [&ui, &session](ayt::device::KeyCode key, bool down,
                                      bool /*repeat*/) {
        const int uiKey = static_cast<int>(ayt::ui::fromDeviceKey(key));
        if (down) return session.onKeyDown(uiKey) || ui.onKeyDown(uiKey);
        session.onKeyUp(uiKey);
        return ui.onKeyUp(uiKey);
    };
    callbacks.onTextCommit = [&ui](const std::string& text) {
        return !text.empty()
            && ui.onDeviceChar(text.data(), static_cast<int>(text.size()));
    };
    callbacks.onComposition = [&ui](ayt::device::DeviceInputEventType type,
                                     const std::string& text, int caret) {
        if (type == ayt::device::DeviceInputEventType::CompositionStart) {
            ui.onDeviceCompositionStart(text, caret);
        } else if (type == ayt::device::DeviceInputEventType::CompositionUpdate) {
            ui.onDeviceCompositionUpdate(text, caret);
        } else if (type == ayt::device::DeviceInputEventType::CompositionEnd) {
            ui.onDeviceCompositionEnd("");
        }
    };
    ayt::ui::DeviceInputBridge inputBridge(std::move(callbacks));
    inputBridge.connect(devices);
    inputBridge.bindTextInputFocus(ui);

    LARGE_INTEGER frequency{};
    LARGE_INTEGER previous{};
    ::QueryPerformanceFrequency(&frequency);
    ::QueryPerformanceCounter(&previous);
    while (state.running && window.isWindowValid()) {
        devices.pollEvents();
        session.pumpDeferred();

        LARGE_INTEGER now{};
        ::QueryPerformanceCounter(&now);
        float dt = static_cast<float>(
            static_cast<double>(now.QuadPart - previous.QuadPart)
            / static_cast<double>(frequency.QuadPart));
        previous = now;
        dt = std::clamp(dt, 0.0f, 0.1f);

        ayt::render::ClearDesc clear{};
        clear.r = 0.08f;
        clear.g = 0.085f;
        clear.b = 0.10f;
        clear.a = 1.0f;
        renderer.beginCompositeFrame(clear,
            static_cast<uint16_t>(state.clientWidth),
            static_cast<uint16_t>(state.clientHeight));
        uiBackend.setFramebufferSize(
            static_cast<uint16_t>(state.clientWidth),
            static_cast<uint16_t>(state.clientHeight));
        ui.update(dt);
        ui.layout();
        ui.populateFrame();
        ui.flushFrame();
        renderer.endFrame();
    }

    session.detach();
    ui.shutdown();
    uiBackend.shutdown();
    renderer.shutdown();
    devices.shutdown();
    return 0;
}
