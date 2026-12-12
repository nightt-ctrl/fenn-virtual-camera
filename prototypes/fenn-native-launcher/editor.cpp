#define UNICODE
#define _UNICODE
#include <windows.h>
#include <algorithm>

namespace {
constexpr wchar_t window_class[] = L"FennEditorPrototype";

void paint(HWND window)
{
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(window, &paint);
    RECT client{};
    GetClientRect(window, &client);
    HBRUSH background = CreateSolidBrush(RGB(23, 26, 30));
    FillRect(dc, &client, background);
    DeleteObject(background);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(232, 235, 239));
    RECT title{24, 20, client.right - 24, 50};
    DrawTextW(dc, L"Fenn Virtual Camera", -1, &title, DT_LEFT | DT_SINGLELINE);
    RECT subtitle{24, 48, client.right - 24, 76};
    SetTextColor(dc, RGB(163, 174, 188));
    DrawTextW(dc, L"Editor prototype - test image", -1, &subtitle, DT_LEFT | DT_SINGLELINE);

    const int available_width = std::max(16, static_cast<int>(client.right) - 48);
    const int available_height = std::max(9, static_cast<int>(client.bottom) - 130);
    const int width = std::min(available_width, available_height * 16 / 9);
    const int height = width * 9 / 16;
    const int left = (client.right - width) / 2;
    const int top = 92 + (available_height - height) / 2;
    constexpr COLORREF colors[] = {
        RGB(220, 220, 220), RGB(224, 202, 61), RGB(68, 196, 195),
        RGB(69, 177, 99), RGB(176, 87, 171), RGB(211, 77, 81), RGB(64, 103, 190),
    };
    for (int index = 0; index < 7; ++index) {
        RECT bar{left + width * index / 7, top, left + width * (index + 1) / 7, top + height};
        HBRUSH brush = CreateSolidBrush(colors[index]);
        FillRect(dc, &bar, brush);
        DeleteObject(brush);
    }
    EndPaint(window, &paint);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_PAINT:
        paint(window);
        return 0;
    case WM_SIZE:
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    if (HWND existing = FindWindowW(window_class, nullptr)) {
        ShowWindow(existing, SW_RESTORE);
        SetForegroundWindow(existing);
        return 0;
    }
    SetProcessDPIAware();
    WNDCLASSW type{};
    type.lpfnWndProc = window_proc;
    type.hInstance = instance;
    type.lpszClassName = window_class;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&type)) {
        return 1;
    }
    HWND window = CreateWindowExW(
        0, window_class, L"Fenn Virtual Camera - Editor Prototype",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 960, 650,
        nullptr, nullptr, instance, nullptr);
    if (!window) {
        return 1;
    }
    ShowWindow(window, show);
    MSG message{};
    int result;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return result == -1 ? 1 : 0;
}
