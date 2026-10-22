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
#include <shellapi.h>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>

#include "TilemapEditorSession.h"
#include "TilemapEditorStartup.h"
#include "TilemapVisuals.h"

#include <AYDevice/DeviceManager.h>
#include <AYRenderer.h>
#include <AYRenderer/RenderTypes.h>
#include <AYRenderer/UIRenderBackend.h>
#include <AYUI/ColorPicker.h>
#include <AYUI/DeviceInputBridge.h>
#include <AYUI/Theme.h>
#include <AYUI/UIKeyCode.h>
#include <AYUI/UIManager.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>
#include <sys/stat.h>
#include <unordered_map>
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
    wchar_t executablePath[MAX_PATH]{};
    const DWORD pathLength = ::GetModuleFileNameW(
        nullptr, executablePath, MAX_PATH);
    if (pathLength > 0u && pathLength < MAX_PATH) {
        const std::filesystem::path bundled =
            std::filesystem::path(executablePath).parent_path()
            / L"assets" / L"ay2d_editor.ui.json";
        std::error_code error;
        if (std::filesystem::is_regular_file(bundled, error)) {
            const auto encoded = bundled.generic_u8string();
            return {encoded.begin(), encoded.end()};
        }
    }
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

ayt::ui::ImageTextureHandle createPaletteTexture(
    ayt::render::UIRenderBackend& backend)
{
    constexpr uint32_t gridSize = 16u;
    constexpr uint32_t swatchSize = 8u;
    constexpr uint32_t textureSize = gridSize * swatchSize;
    std::vector<uint8_t> bgra(
        static_cast<size_t>(textureSize) * textureSize * 4u, 255u);
    for (uint32_t tileId = 0u; tileId < 256u; ++tileId) {
        const ayt::math::FVector4 color =
            ayt::ay2d::editor::placeholderTileColor(tileId);
        const auto channel = [](float value) {
            return static_cast<uint8_t>(std::round(
                std::clamp(value, 0.0f, 1.0f) * 255.0f));
        };
        const uint32_t originX = (tileId % gridSize) * swatchSize;
        const uint32_t originY = (tileId / gridSize) * swatchSize;
        for (uint32_t y = 0u; y < swatchSize; ++y) {
            for (uint32_t x = 0u; x < swatchSize; ++x) {
                const size_t pixel = (
                    static_cast<size_t>(originY + y) * textureSize
                    + originX + x) * 4u;
                bgra[pixel + 0u] = channel(color.z);
                bgra[pixel + 1u] = channel(color.y);
                bgra[pixel + 2u] = channel(color.x);
                bgra[pixel + 3u] = 255u;
            }
        }
    }

    ayt::ui::ImageTextureHandle texture;
    texture.handle = backend.createUiTexture(
        static_cast<uint16_t>(textureSize),
        static_cast<uint16_t>(textureSize), bgra.data());
    texture.width = static_cast<int>(textureSize);
    texture.height = static_cast<int>(textureSize);
    texture.format = ayt::ui::TextureFormat::RGBA8;
    return texture;
}

std::string wideToUtf8(const wchar_t* text)
{
    if (text == nullptr || *text == L'\0') return {};
    const int count = ::WideCharToMultiByte(CP_UTF8, 0, text, -1,
                                             nullptr, 0, nullptr, nullptr);
    if (count <= 1) return {};
    std::string result(static_cast<size_t>(count), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), count,
                          nullptr, nullptr);
    result.resize(static_cast<size_t>(count - 1));
    return result;
}

std::filesystem::path paletteSettingsPath()
{
    wchar_t localAppData[MAX_PATH] = {};
    const DWORD length = ::GetEnvironmentVariableW(
        L"LOCALAPPDATA", localAppData, MAX_PATH);
    std::filesystem::path directory;
    if (length > 0u && length < MAX_PATH) {
        directory = std::filesystem::path(localAppData)
            / L"AliyatEngine" / L"AY2D";
    } else {
        wchar_t executable[MAX_PATH] = {};
        ::GetModuleFileNameW(nullptr, executable, MAX_PATH);
        directory = std::filesystem::path(executable).parent_path();
    }
    std::error_code ignored;
    std::filesystem::create_directories(directory, ignored);
    return directory / L"color-palettes.json";
}

std::wstring utf8ToWide(const std::string& text)
{
    if (text.empty()) return {};
    const int count = ::MultiByteToWideChar(
        CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (count <= 0) return {};
    std::wstring result(static_cast<size_t>(count), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, text.data(),
                          static_cast<int>(text.size()), result.data(), count);
    return result;
}

std::vector<ayt::ui::ColorPaletteBank> loadColorPalettes(
    const std::filesystem::path& path)
{
    std::ifstream input(path);
    if (!input) return {};
    try {
        const nlohmann::json root = nlohmann::json::parse(input);
        std::vector<ayt::ui::ColorPaletteBank> result;
        for (const auto& bankJson : root.value(
                 "palettes", nlohmann::json::array())) {
            ayt::ui::ColorPaletteBank bank;
            bank.name = utf8ToWide(bankJson.value("name", ""));
            for (const auto& colorJson : bankJson.value(
                     "colors", nlohmann::json::array())) {
                if (!colorJson.is_array() || colorJson.size() != 4u) continue;
                bank.colors.push_back({
                    colorJson[0].get<float>(), colorJson[1].get<float>(),
                    colorJson[2].get<float>(), colorJson[3].get<float>()});
            }
            if (!bank.name.empty()) result.push_back(std::move(bank));
        }
        return result;
    } catch (...) {
        return {};
    }
}

void saveColorPalettes(
    const std::filesystem::path& path,
    const std::vector<ayt::ui::ColorPaletteBank>& palettes)
{
    nlohmann::json root;
    root["palettes"] = nlohmann::json::array();
    for (const ayt::ui::ColorPaletteBank& bank : palettes) {
        nlohmann::json bankJson;
        bankJson["name"] = wideToUtf8(bank.name.c_str());
        bankJson["colors"] = nlohmann::json::array();
        for (const ayt::math::FVector4& color : bank.colors) {
            bankJson["colors"].push_back(
                {color.x, color.y, color.z, color.w});
        }
        root["palettes"].push_back(std::move(bankJson));
    }
    std::ofstream output(path, std::ios::trunc);
    if (output) output << root.dump(2);
}

std::string showOpenDialog(HWND owner)
{
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter =
        L"Tilemap Source (*.tls;*.aytilemap.json)\0*.tls;*.aytilemap.json\0All\0*.*\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!::GetOpenFileNameW(&dialog)) return {};
    return wideToUtf8(file);
}

std::string showSaveDialog(HWND owner)
{
    wchar_t file[MAX_PATH] = L"untitled.tls";
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter =
        L"Tilemap Source (*.tls)\0*.tls\0All\0*.*\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!::GetSaveFileNameW(&dialog)) return {};
    return wideToUtf8(file);
}

std::string showAtlasDialog(HWND owner)
{
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter =
        L"PNG tile sheets (*.png)\0*.png\0All files\0*.*\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!::GetOpenFileNameW(&dialog)) return {};
    return wideToUtf8(file);
}

std::string showTilesetDialog(HWND owner)
{
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter =
        L"Tiled tilesets (*.tsx;*.tsj;*.json)\0*.tsx;*.tsj;*.json\0All files\0*.*\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!::GetOpenFileNameW(&dialog)) return {};
    return wideToUtf8(file);
}

class AtlasImageCache {
public:
    explicit AtlasImageCache(ayt::render::UIRenderBackend& backend)
        : _backend(backend) {}

    bool load(const std::string& sourcePath,
              ayt::ay2d::editor::AtlasImageData& output,
              std::string& error)
    {
        std::error_code pathError;
        std::filesystem::path path = std::filesystem::absolute(
            std::filesystem::u8path(sourcePath), pathError);
        if (pathError) path = std::filesystem::u8path(sourcePath);
        path = path.lexically_normal();
        const auto utf8Key = path.generic_u8string();
        const std::string key(utf8Key.begin(), utf8Key.end());
        const auto cached = _images.find(key);
        if (cached != _images.end()) {
            output = cached->second;
            error.clear();
            return true;
        }

        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input) {
            error = "Could not open the source image.";
            return false;
        }
        const std::streamoff size = input.tellg();
        if (size <= 0
            || size > (std::numeric_limits<int>::max)()) {
            error = "The source image is empty or too large.";
            return false;
        }
        input.seekg(0, std::ios::beg);
        std::vector<uint8_t> encoded(static_cast<size_t>(size));
        if (!input.read(reinterpret_cast<char*>(encoded.data()), size)) {
            error = "Could not read the source image.";
            return false;
        }
        int width = 0;
        int height = 0;
        int components = 0;
        if (stbi_info_from_memory(
                encoded.data(), static_cast<int>(encoded.size()),
                &width, &height, &components) == 0
            || width <= 0 || height <= 0
            || width > (std::numeric_limits<uint16_t>::max)()
            || height > (std::numeric_limits<uint16_t>::max)()
            || static_cast<uint64_t>(width) * static_cast<uint64_t>(height)
                > ayt::ay2d::editor::AtlasImageData::kMaxPixelCount) {
            error = "Image dimensions exceed the editor atlas budget.";
            return false;
        }
        stbi_uc* rgba = stbi_load_from_memory(
            encoded.data(), static_cast<int>(encoded.size()),
            &width, &height, &components, 4);
        if (rgba == nullptr || width <= 0 || height <= 0
            || width > (std::numeric_limits<uint16_t>::max)()
            || height > (std::numeric_limits<uint16_t>::max)()) {
            error = rgba == nullptr && stbi_failure_reason() != nullptr
                ? stbi_failure_reason()
                : "Image dimensions are not supported by the UI renderer.";
            if (rgba != nullptr) stbi_image_free(rgba);
            return false;
        }
        ayt::ay2d::editor::AtlasImageData image;
        image.width = static_cast<uint32_t>(width);
        image.height = static_cast<uint32_t>(height);
        const size_t byteCount = static_cast<size_t>(width) * height * 4u;
        image.bgraPixels.assign(rgba, rgba + byteCount);
        stbi_image_free(rgba);
        for (size_t index = 0u; index < byteCount; index += 4u) {
            std::swap(image.bgraPixels[index + 0u],
                      image.bgraPixels[index + 2u]);
        }
        image.texture.handle = _backend.createUiTexture(
            static_cast<uint16_t>(width), static_cast<uint16_t>(height),
            image.bgraPixels.data());
        if (image.texture.handle == nullptr) {
            error = "The renderer could not create the atlas texture.";
            return false;
        }
        image.texture.width = width;
        image.texture.height = height;
        image.texture.format = ayt::ui::TextureFormat::RGBA8;
        _images.emplace(key, image);
        output = std::move(image);
        error.clear();
        return true;
    }

    void clear()
    {
        for (const auto& [path, image] : _images) {
            (void)path;
            if (image.texture.isValid()) {
                _backend.releaseUiTexture(image.texture.handle);
            }
        }
        _images.clear();
    }

private:
    ayt::render::UIRenderBackend& _backend;
    std::unordered_map<std::string,
        ayt::ay2d::editor::AtlasImageData> _images;
};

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
    int argumentCount = 0;
    LPWSTR* arguments = ::CommandLineToArgvW(
        ::GetCommandLineW(), &argumentCount);
    if (arguments == nullptr) return 2;
    std::vector<std::wstring> startupArguments;
    for (int index = 1; index < argumentCount; ++index)
        startupArguments.emplace_back(arguments[index]);
    ::LocalFree(arguments);
    const auto startup = ayt::ay2d::editor::parseTilemapEditorStartup(
        startupArguments);
    if (!startup.error.empty()) {
        ::MessageBoxW(nullptr, startup.error.c_str(),
                      L"AY2D Tilemap Editor", MB_OK | MB_ICONERROR);
        return 2;
    }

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

    const ayt::ui::ImageTextureHandle paletteTexture =
        createPaletteTexture(uiBackend);
    AtlasImageCache atlasImages(uiBackend);
    const std::filesystem::path colorPalettePath = paletteSettingsPath();
    ayt::ay2d::editor::TilemapEditorSession session;
    session.setPaletteTexture(paletteTexture);
    session.setColorPalettes(loadColorPalettes(colorPalettePath));
    session.setPaletteUpdater([colorPalettePath](
        const std::vector<ayt::ui::ColorPaletteBank>& palettes) {
        saveColorPalettes(colorPalettePath, palettes);
    });
    session.setOpenPathPicker([hwnd]() { return showOpenDialog(hwnd); });
    session.setSavePathPicker([hwnd]() { return showSaveDialog(hwnd); });
    session.setAtlasPathPicker([hwnd]() { return showAtlasDialog(hwnd); });
    session.setTilesetPathPicker([hwnd]() { return showTilesetDialog(hwnd); });
    session.setAtlasImageLoader([&atlasImages](
        const std::string& path, ayt::ay2d::editor::AtlasImageData& image,
        std::string& error) {
        return atlasImages.load(path, image, error);
    });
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
        if (paletteTexture.isValid()) {
            uiBackend.releaseUiTexture(paletteTexture.handle);
        }
        atlasImages.clear();
        uiBackend.shutdown();
        renderer.shutdown();
        devices.shutdown();
        return 1;
    }
    if (!startup.documentPath.empty()) {
        try {
            session.open(wideToUtf8(startup.documentPath.c_str()));
        } catch (const std::exception& error) {
            std::fprintf(stderr, "[AY2D_Editor] document open exception: %s\n",
                         error.what());
            const std::wstring message = utf8ToWide(error.what());
            ::MessageBoxW(hwnd, message.c_str(), L"Tilemap open failed",
                          MB_OK | MB_ICONERROR);
        }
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
        session.onKeyUp(ayt::ui::UIKey_Shift);
        session.onKeyUp(ayt::ui::UIKey_Space);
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
    if (paletteTexture.isValid()) {
        uiBackend.releaseUiTexture(paletteTexture.handle);
    }
    atlasImages.clear();
    uiBackend.shutdown();
    renderer.shutdown();
    devices.shutdown();
    return 0;
}
