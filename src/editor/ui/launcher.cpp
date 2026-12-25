#include "launcher.h"
#include "project.h"
#include "editor.h"
#include "resource.h"
#include "tools/languages.h"
#include "textio.h"
#include <shobjidl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;
namespace {
constexpr wchar_t kClass[] = L"PineappleLauncher";
constexpr int kNew = 2001, kOpen = 2002, kPreview = 2003, kEditor = 2004;
struct LauncherState {
    fs::path file;
    ProjectSettings settings;
    HWND details = nullptr;
    HWND preview = nullptr;
    HWND editor = nullptr;
    HFONT titleFont = nullptr;
    HICON avatar = nullptr;
};
struct NewResult { fs::path file; ProjectSettings settings; };

std::wstring Text(HWND window, int id)
{
    HWND control = GetDlgItem(window, id);
    int length = GetWindowTextLengthW(control);
    std::wstring result(length + 1, L'\0');
    GetWindowTextW(control, result.data(), length + 1);
    result.resize(length);
    return result;
}
fs::path Documents()
{
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &path))) {
        fs::path result(path);
        CoTaskMemFree(path);
        return result;
    }
    return fs::current_path();
}
fs::path PickPath(HWND owner, bool folder)
{
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&dialog)))) return {};
    DWORD options = 0;
    if (SUCCEEDED(dialog->GetOptions(&options)))
        dialog->SetOptions(options | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    if (!folder) {
        const COMDLG_FILTERSPEC filters[] = {{L"Проекты Pineapple-1x", L"*.pineapple"}};
        dialog->SetFileTypes(1, filters);
    }
    fs::path result;
    if (SUCCEEDED(dialog->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                result = path;
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    dialog->Release();
    return result;
}
void SetCdn(HWND dialog, int provider)
{
    if (provider == 2) return;
    if (provider == 3) {
        SetDlgItemTextW(dialog, IDC_THREE_URL, L"https://cdnjs.cloudflare.com/ajax/libs/three.js/0.160.0/three.module.min.js");
        SetDlgItemTextW(dialog, IDC_PHASER_URL, L"https://cdnjs.cloudflare.com/ajax/libs/phaser/3.90.0/phaser.min.js");
        return;
    }
    SetDlgItemTextW(dialog, IDC_THREE_URL, provider == 0
        ? L"https://cdn.jsdelivr.net/npm/three@0.182.0/build/three.module.js"
        : L"https://unpkg.com/three@0.182.0/build/three.module.js");
    SetDlgItemTextW(dialog, IDC_PHASER_URL, provider == 0
        ? L"https://cdn.jsdelivr.net/npm/phaser@3.90.0/dist/phaser.min.js"
        : L"https://unpkg.com/phaser@3.90.0/dist/phaser.min.js");
}
void ApplyProfile(HWND dialog, int profile)
{
    if (profile == 0) return;
    CheckDlgButton(dialog, IDC_THREE, profile == 2 ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, IDC_PHASER, profile == 1 ? BST_CHECKED : BST_UNCHECKED);
    SendDlgItemMessageW(dialog, IDC_MARKUP, CB_SETCURSEL, profile == 3 ? 0 : 1, 0);
}
INT_PTR CALLBACK NewDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_INITDIALOG: {
        SetWindowLongPtrW(dialog, DWLP_USER, lParam);
        SetDlgItemTextW(dialog, IDC_NAME, L"MyGame");
        SetDlgItemTextW(dialog, IDC_FOLDER, Documents().c_str());
        auto add = [dialog](int id, const wchar_t* value) {
            SendDlgItemMessageW(dialog, id, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value));
        };
        add(IDC_MARKUP, L"HTML");
        add(IDC_MARKUP, L"HTML5 (Canvas)");
        add(IDC_MARKUP, L"HTM");
        add(IDC_MARKUP, L"XHTML 1.0");
        add(IDC_MARKUP, L"HTML 3.2");
        add(IDC_MARKUP, L"HTML 4.01");
        add(IDC_LANGUAGE, L"TypeScript");
        add(IDC_LANGUAGE, L"JavaScript");
        add(IDC_LANGUAGE, L"Dart");
        add(IDC_LANGUAGE, L"ReScript");
        add(IDC_LANGUAGE, L"Go");
        add(IDC_CDN, L"jsDelivr");
        add(IDC_CDN, L"unpkg");
        add(IDC_CDN, L"Свой адрес");
        add(IDC_CDN, L"cdnjs");
        add(IDC_PROFILE, L"Вручную");
        add(IDC_PROFILE, L"2D — Phaser");
        add(IDC_PROFILE, L"3D — Three.js");
        add(IDC_PROFILE, L"Без библиотек");
        add(IDC_CUSTOM_TYPE, L"JavaScript (script)");
        add(IDC_CUSTOM_TYPE, L"ES-модуль");
        add(IDC_CUSTOM_TYPE, L"WebAssembly (.wasm)");
        add(IDC_FRAMEWORK, L"Vanilla");
        add(IDC_FRAMEWORK, L"React");
        add(IDC_FRAMEWORK, L"Next.js");
        add(IDC_RUNTIME, L"Браузер");
        add(IDC_RUNTIME, L"Node.js");
        add(IDC_RUNTIME, L"Bun");
        add(IDC_RUNTIME, L"Deno");
        SendDlgItemMessageW(dialog, IDC_FRAMEWORK, CB_SETCURSEL, 0, 0);
        SendDlgItemMessageW(dialog, IDC_RUNTIME, CB_SETCURSEL, 0, 0);
        SendDlgItemMessageW(dialog, IDC_MARKUP, CB_SETCURSEL, 1, 0);
        SendDlgItemMessageW(dialog, IDC_LANGUAGE, CB_SETCURSEL, 0, 0);
        SendDlgItemMessageW(dialog, IDC_CDN, CB_SETCURSEL, 0, 0);
        SendDlgItemMessageW(dialog, IDC_CUSTOM_TYPE, CB_SETCURSEL, 0, 0);
        SendDlgItemMessageW(dialog, IDC_PROFILE, CB_SETCURSEL, 1, 0);
        SetCdn(dialog, 0);
        ApplyProfile(dialog, 1);
        return TRUE;
    }
    case WM_COMMAND:
        if ((LOWORD(wParam) == IDC_FRAMEWORK && HIWORD(wParam) == CBN_SELCHANGE &&
             SendDlgItemMessageW(dialog, IDC_FRAMEWORK, CB_GETCURSEL, 0, 0) > 0) ||
            (LOWORD(wParam) == IDC_WEBGPU && IsDlgButtonChecked(dialog, IDC_WEBGPU) == BST_CHECKED)) {
            if (SendDlgItemMessageW(dialog, IDC_RUNTIME, CB_GETCURSEL, 0, 0) == 0)
                SendDlgItemMessageW(dialog, IDC_RUNTIME, CB_SETCURSEL, 1, 0);
            SendDlgItemMessageW(dialog, IDC_MARKUP, CB_SETCURSEL, 1, 0);
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_PROFILE && HIWORD(wParam) == CBN_SELCHANGE) {
            ApplyProfile(dialog, static_cast<int>(SendDlgItemMessageW(dialog, IDC_PROFILE, CB_GETCURSEL, 0, 0)));
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_LANGUAGE && HIWORD(wParam) == CBN_SELCHANGE &&
            SendDlgItemMessageW(dialog, IDC_LANGUAGE, CB_GETCURSEL, 0, 0) >= 2) {
            SendDlgItemMessageW(dialog, IDC_MARKUP, CB_SETCURSEL, 1, 0);
            SendDlgItemMessageW(dialog, IDC_FRAMEWORK, CB_SETCURSEL, 0, 0);
            SendDlgItemMessageW(dialog, IDC_RUNTIME, CB_SETCURSEL, 0, 0);
            CheckDlgButton(dialog, IDC_WEBGPU, BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_THREE, BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_PHASER, BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_CUSTOM, BST_UNCHECKED);
            SendDlgItemMessageW(dialog, IDC_PROFILE, CB_SETCURSEL, 3, 0);
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_MARKUP && HIWORD(wParam) == CBN_SELCHANGE &&
            SendDlgItemMessageW(dialog, IDC_MARKUP, CB_GETCURSEL, 0, 0) != 1) {
            SendDlgItemMessageW(dialog, IDC_FRAMEWORK, CB_SETCURSEL, 0, 0);
            SendDlgItemMessageW(dialog, IDC_RUNTIME, CB_SETCURSEL, 0, 0);
            SendDlgItemMessageW(dialog, IDC_LANGUAGE, CB_SETCURSEL, 0, 0);
            CheckDlgButton(dialog, IDC_WEBGPU, BST_UNCHECKED);
        }
        if (((LOWORD(wParam) == IDC_THREE || LOWORD(wParam) == IDC_PHASER) && HIWORD(wParam) == BN_CLICKED) ||
            (LOWORD(wParam) == IDC_MARKUP && HIWORD(wParam) == CBN_SELCHANGE)) {
            SendDlgItemMessageW(dialog, IDC_PROFILE, CB_SETCURSEL, 0, 0);
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_BROWSE) {
            fs::path folder = PickPath(dialog, true);
            if (!folder.empty()) SetDlgItemTextW(dialog, IDC_FOLDER, folder.c_str());
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_CDN && HIWORD(wParam) == CBN_SELCHANGE) {
            SetCdn(dialog, static_cast<int>(SendDlgItemMessageW(dialog, IDC_CDN, CB_GETCURSEL, 0, 0)));
            return TRUE;
        }
        if (LOWORD(wParam) == IDOK) {
            auto* result = reinterpret_cast<NewResult*>(GetWindowLongPtrW(dialog, DWLP_USER));
            ProjectSettings settings;
            settings.name = Text(dialog, IDC_NAME);
            const char* markups[]={"html","html5","htm","xhtml","html3","html4"};
            const char* languages[]={"typescript","javascript","dart","rescript","go"};
            int mi=(int)SendDlgItemMessageW(dialog, IDC_MARKUP, CB_GETCURSEL, 0, 0);
            int li=(int)SendDlgItemMessageW(dialog, IDC_LANGUAGE, CB_GETCURSEL, 0, 0);
            settings.markup=markups[mi>=0 && mi<6?mi:1];
            settings.language=languages[li>=0 && li<5?li:0];
            settings.html5=settings.markup=="html5";
            settings.typescript=li==0;
            settings.framework = (int)SendDlgItemMessageW(dialog, IDC_FRAMEWORK, CB_GETCURSEL, 0, 0);
            settings.runtime = (int)SendDlgItemMessageW(dialog, IDC_RUNTIME, CB_GETCURSEL, 0, 0);
            settings.webgpu = IsDlgButtonChecked(dialog, IDC_WEBGPU) == BST_CHECKED;
            if ((settings.framework || settings.webgpu) && settings.runtime == 0) settings.runtime = 1;
            if (settings.framework || settings.webgpu) { settings.html5 = true; settings.markup="html5"; }
            if (IsDlgButtonChecked(dialog, IDC_THREE) == BST_CHECKED) {
                settings.threeUrl = Text(dialog, IDC_THREE_URL);
                if (settings.threeUrl.empty()) {
                    MessageBoxW(dialog, L"Укажите адрес Three.js.", L"Pineapple-1x", MB_OK | MB_ICONWARNING);
                    return TRUE;
                }
            }
            if (IsDlgButtonChecked(dialog, IDC_PHASER) == BST_CHECKED) {
                settings.phaserUrl = Text(dialog, IDC_PHASER_URL);
                if (settings.phaserUrl.empty()) {
                    MessageBoxW(dialog, L"Укажите адрес Phaser.", L"Pineapple-1x", MB_OK | MB_ICONWARNING);
                    return TRUE;
                }
            }
            if (IsDlgButtonChecked(dialog, IDC_CUSTOM) == BST_CHECKED) {
                settings.customUrl = Text(dialog, IDC_CUSTOM_URL);
                settings.customType = static_cast<int>(SendDlgItemMessageW(dialog, IDC_CUSTOM_TYPE, CB_GETCURSEL, 0, 0));
                if (settings.customUrl.empty() || settings.customType < 0) {
                    MessageBoxW(dialog, L"Укажите ссылку и тип библиотеки.", L"Pineapple-1x", MB_OK | MB_ICONWARNING);
                    return TRUE;
                }
            }
            std::wstring error = CreateProject(fs::path(Text(dialog, IDC_FOLDER)), settings, result->file);
            if (!error.empty()) {
                MessageBoxW(dialog, error.c_str(), L"Pineapple-1x", MB_OK | MB_ICONWARNING);
                return TRUE;
            }
            result->settings = std::move(settings);
            EndDialog(dialog, IDOK);
            return TRUE;
        }
        if (LOWORD(wParam) == IDCANCEL) {
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}
HWND Control(HWND parent, const wchar_t* cls, const wchar_t* label, DWORD style,
             int x, int y, int width, int height, int id = 0)
{
    HWND control = CreateWindowExW(0, cls, label, WS_CHILD | WS_VISIBLE | style,
        x, y, width, height, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    return control;
}
void DisplayProject(LauncherState& state)
{
    const auto& s = state.settings;
    std::wstring info = L"Проект: " + s.name + L"\r\n" + state.file.wstring() +
        L"\r\n" + FromUtf8(MarkupName(s)) + L"  /  " +
        FromUtf8(s.language.empty()?(s.typescript?"TypeScript":"JavaScript"):s.language) +
        L"\r\nThree.js: " + (s.threeUrl.empty() ? L"выключен" : s.threeUrl) +
        L"\r\nPhaser: " + (s.phaserUrl.empty() ? L"выключен" : s.phaserUrl) +
        L"\r\nСвоя библиотека: " + (s.customUrl.empty() ? L"выключена" : s.customUrl) +
        L"\r\nСтек: " + std::wstring(s.framework==2?L"Next.js":s.framework==1?L"React":L"Vanilla") +
        L" / " + (s.runtime==1?L"Node.js":s.runtime==2?L"Bun":s.runtime==3?L"Deno":L"Браузер") +
        (s.webgpu?L" / WebGPU":L"");
    SetWindowTextW(state.details, info.c_str());
    EnableWindow(state.preview, TRUE);
    EnableWindow(state.editor, TRUE);
}
LRESULT CALLBACK LauncherProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto* state = reinterpret_cast<LauncherState*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        state = static_cast<LauncherState*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(window, message, wParam, lParam);
    switch (message) {
    case WM_CREATE: {
        state->avatar=(HICON)LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDI_APP_ICON),
            IMAGE_ICON,82,82,LR_DEFAULTCOLOR);
        if(state->avatar) {
            HWND logo=Control(window,L"STATIC",L"",SS_ICON|SS_CENTERIMAGE,595,10,90,82);
            SendMessageW(logo,STM_SETIMAGE,IMAGE_ICON,(LPARAM)state->avatar);
        }
        HWND title = Control(window, L"STATIC", L"Pineapple-1x", 0, 24, 20, 480, 40);
        state->titleFont = CreateFontW(30, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
            DEFAULT_PITCH, L"Segoe UI");
        if (state->titleFont) SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(state->titleFont), TRUE);
        Control(window, L"STATIC", L"Выберите проект или создайте новый.", 0, 25, 68, 530, 24);
        Control(window, L"BUTTON", L"Создать проект...", WS_TABSTOP | BS_PUSHBUTTON, 24, 104, 155, 34, kNew);
        Control(window, L"BUTTON", L"Открыть проект...", WS_TABSTOP | BS_PUSHBUTTON, 190, 104, 155, 34, kOpen);
        state->preview = Control(window, L"BUTTON", L"Запустить проект", WS_TABSTOP | BS_PUSHBUTTON, 356, 104, 180, 34, kPreview);
        EnableWindow(state->preview, FALSE);
        state->editor = Control(window, L"BUTTON", L"Редактор", WS_TABSTOP | BS_PUSHBUTTON, 547, 104, 135, 34, kEditor);
        EnableWindow(state->editor, FALSE);
        Control(window, L"STATIC", L"", SS_ETCHEDHORZ, 24, 157, 650, 2);
        state->details = Control(window, L"STATIC", L"Проект пока не открыт.", SS_LEFT, 24, 176, 665, 205);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == kEditor && !state->file.empty()) {
            RunEditor(window, state->file.parent_path());
            return 0;
        }
        if (LOWORD(wParam) == kNew) {
            NewResult result;
            if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_NEW), window,
                                NewDialog, reinterpret_cast<LPARAM>(&result)) == IDOK) {
                state->file = result.file;
                state->settings = std::move(result.settings);
                DisplayProject(*state);
            }
            return 0;
        }
        if (LOWORD(wParam) == kOpen) {
            fs::path file = PickPath(window, false);
            if (!file.empty()) {
                ProjectSettings settings;
                std::wstring error = LoadProject(file, settings);
                if (!error.empty()) MessageBoxW(window, error.c_str(), L"Pineapple-1x", MB_OK | MB_ICONWARNING);
                else {
                    state->file = file;
                    state->settings = std::move(settings);
                    DisplayProject(*state);
                }
            }
            return 0;
        }
        if (LOWORD(wParam) == kPreview && !state->file.empty()) {
            fs::path root = state->file.parent_path();
            fs::path index = fs::exists(root / L"pineapple-run.cmd") ? root / L"pineapple-run.cmd" : root / MarkupFile(state->settings);
            if (reinterpret_cast<INT_PTR>(ShellExecuteW(window, L"open", index.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                MessageBoxW(window, L"Не удалось открыть index.html.", L"Pineapple-1x", MB_OK | MB_ICONWARNING);
            return 0;
        }
        break;
    case WM_DESTROY:
        if (state->titleFont) DeleteObject(state->titleFont);
        if (state->avatar) DestroyIcon(state->avatar);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

int RunLauncher(HINSTANCE instance, int showCommand)
{
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(com)) return 1;
    WNDCLASSW cls{};
    cls.lpfnWndProc = LauncherProc;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP_ICON));
    cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    cls.lpszClassName = kClass;
    if (!RegisterClassW(&cls)) { CoUninitialize(); return 1; }
    LauncherState state;
    HWND window = CreateWindowExW(0, kClass, L"Pineapple-1x — проекты",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 740, 450,
        nullptr, nullptr, instance, &state);
    if (!window) { CoUninitialize(); return 1; }
    ShowWindow(window, showCommand);
    UpdateWindow(window);
    MSG message{};
    int result;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    CoUninitialize();
    return result == -1 ? 1 : static_cast<int>(message.wParam);
}
