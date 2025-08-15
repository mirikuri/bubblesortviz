#define UNICODE
#define _UNICODE
#include <windows.h>
#include <vector>
#include <algorithm>
#include <ctime>

// ----------------- Config -----------------
static const int kNumBars = 64;          // количество столбиков
static const int kTimerDelayMs = 16;     // ~60 FPS
static const int kBarPadding = 2;        // отступ между столбиками
static const int kTopBottomMargin = 20;  // отступы сверху/снизу

// Цвета (BGR, т.к. в WinAPI COLORREF = 0x00BBGGRR)
static const COLORREF kClrBackground = RGB(18, 18, 20);
static const COLORREF kClrBar = RGB(90, 170, 255);
static const COLORREF kClrCompareA = RGB(255, 120, 120);
static const COLORREF kClrCompareB = RGB(255, 195, 85);
static const COLORREF kClrSorted = RGB(120, 220, 170);
static const COLORREF kClrText = RGB(230, 230, 235);

// ----------------- Globals -----------------
HINSTANCE g_hInst;
HWND g_hWnd;
HWND g_btnShuffle;
HWND g_btnPause;

std::vector<int> g_arr;  // значения 1..100
int g_i = 0;             // внешний индекс пузырька
int g_j = 0;             // внутренний индекс сравнения
bool g_isSorting = true; // идёт ли анимация
UINT_PTR g_timer = 1;

// ----------------- Helpers -----------------
void ShuffleArray() {
    g_arr.clear();
    g_arr.reserve(kNumBars);
    for (int i = 0; i < kNumBars; ++i) {
        g_arr.push_back(1 + rand() % 100); // 1..100
    }
    g_i = 0;
    g_j = 0;
}

void StartTimer(HWND hWnd) {
    SetTimer(hWnd, g_timer, kTimerDelayMs, nullptr);
}

void StopTimer(HWND hWnd) {
    KillTimer(hWnd, g_timer);
}

void TogglePause(HWND hWnd) {
    g_isSorting = !g_isSorting;
    SetWindowTextW(g_btnPause, g_isSorting ? L"Pause" : L"Resume");
    if (g_isSorting) StartTimer(hWnd); else StopTimer(hWnd);
}

void Restart(HWND hWnd) {
    ShuffleArray();
    g_isSorting = true;
    SetWindowTextW(g_btnPause, L"Pause");
    StartTimer(hWnd);
    InvalidateRect(hWnd, nullptr, FALSE);
}

void BubbleSortStep() {
    if (!g_isSorting || g_arr.empty()) return;
    if (g_i >= (int)g_arr.size() - 1) {
        // закончено
        g_isSorting = false;
        return;
    }
    // сравнение j и j+1
    if (g_j < (int)g_arr.size() - g_i - 1) {
        if (g_arr[g_j] > g_arr[g_j + 1]) {
            std::swap(g_arr[g_j], g_arr[g_j + 1]);
        }
        g_j++;
    }
    else {
        g_j = 0;
        g_i++;
    }
}

// Рисуем в off-screen буфер, затем BitBlt в окно — меньше мерцание
void PaintBarsDoubleBuffered(HWND hWnd, HDC hdc) {
    RECT rc; GetClientRect(hWnd, &rc);
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, width, height);
    HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

    // фон
    HBRUSH bg = CreateSolidBrush(kClrBackground);
    FillRect(memDC, &rc, bg);
    DeleteObject(bg);

    // заголовок
    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, kClrText);
    const wchar_t* title = L"Bubble Sort — visualizer (Shuffle / Pause to control)";
    TextOutW(memDC, 10, 4, title, lstrlenW(title));

    if (g_arr.empty()) {
        const wchar_t* msg = L"Array is empty";
        TextOutW(memDC, 10, 24, msg, lstrlenW(msg));
    }
    else {
        int bars = (int)g_arr.size();
        // вычисляем ширину столбика
        int barW = max(1, (width - (bars + 1) * kBarPadding) / bars);
        int drawBottom = height - kTopBottomMargin;
        int drawableH = max(1, height - 2 * kTopBottomMargin);

        for (int idx = 0; idx < bars; ++idx) {
            int value = g_arr[idx]; // 1..100
            int barH = (value * drawableH) / 100;
            int x = kBarPadding + idx * (barW + kBarPadding);
            int y = drawBottom - barH;

            COLORREF clr = kClrBar;
            if (idx == g_j)            clr = kClrCompareA;
            else if (idx == g_j + 1)   clr = kClrCompareB;
            else if (idx >= bars - g_i) clr = kClrSorted; // уже отсортированная часть справа

            HBRUSH br = CreateSolidBrush(clr);
            HBRUSH old = (HBRUSH)SelectObject(memDC, br);
            RECT r{ x, y, x + barW, drawBottom };
            RoundRect(memDC, r.left, r.top, r.right, r.bottom, 6, 6);
            SelectObject(memDC, old);
            DeleteObject(br);
        }
    }

    BitBlt(hdc, 0, 0, width, height, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

// ----------------- Window Proc -----------------
LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        // Кнопки управления
        g_btnShuffle = CreateWindowW(L"BUTTON", L"Shuffle", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            10, 40, 90, 28, hWnd, (HMENU)1001, g_hInst, nullptr);
        g_btnPause = CreateWindowW(L"BUTTON", L"Pause", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            110, 40, 90, 28, hWnd, (HMENU)1002, g_hInst, nullptr);
        StartTimer(hWnd);
        return 0;
    }
    case WM_SIZE: {
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;
    }
    case WM_COMMAND: {
        switch (LOWORD(wParam)) {
        case 1001: // Shuffle
            Restart(hWnd);
            break;
        case 1002: // Pause/Resume
            TogglePause(hWnd);
            break;
        }
        return 0;
    }
    case WM_TIMER: {
        BubbleSortStep();
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hWnd, &ps);
        PaintBarsDoubleBuffered(hWnd, hdc);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        StopTimer(hWnd);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}

// ----------------- WinMain -----------------
int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    srand((unsigned)time(nullptr));
    g_hInst = hInstance;
    ShuffleArray();

    const wchar_t CLASS_NAME[] = L"BubbleSortVisualizerWnd";

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); // фон зальём сами, но пусть будет

    RegisterClassW(&wc);

    g_hWnd = CreateWindowExW(
        0, CLASS_NAME, L"Bubble Sort Visualizer — WinAPI",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1000, 600,
        nullptr, nullptr, hInstance, nullptr);

    if (!g_hWnd) return 0;

    ShowWindow(g_hWnd, nCmdShow);
    UpdateWindow(g_hWnd);

    MSG msg{};
    while (GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}
