// Prueba de las lecturas del mod fuera de Windhawk (no toca la barra de tareas).
// Compila el mismo codigo del mod sin la parte de la ventana y muestra en la
// consola lo que el panel y el tooltip ensenarian. Ver tests\run-test.ps1.

#include <windows.h>
#include <cstdarg>
#include <cstdio>

// Sustitutos minimos de las funciones de Windhawk.
static int Wh_GetIntSetting(PCWSTR, ...) { return 1; }
static PCWSTR Wh_GetStringSetting(PCWSTR, ...) { return L""; }
static void Wh_FreeStringSetting(PCWSTR) {}

#define PCMON_NO_UI
#include "../mod/pc-monitor-taskbar.wh.cpp"

int main() {
    SetConsoleOutputCP(CP_UTF8);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    Gdiplus::GdiplusStartup(&token, &input, nullptr);

    Settings st;  // valores por defecto
    InitSamplers();
    wprintf(L"Tarjetas detectadas con DXGI: %d\n", (int)g_adapters.size());
    for (auto& a : g_adapters)
        wprintf(L"  luid=%016llX  %ls  (%.1f GB dedicada)\n", a.luid, a.name.c_str(),
                a.vramTotal / 1073741824.0);

    for (int i = 0; i < 5; i++) {
        Sleep(1000);
        Metrics m = SampleAll(st);
        auto lines = BuildLines(m, st);
        std::wstring panel;
        for (auto& l : lines) {
            for (auto& s : l) panel += s.text;
            panel += L"\n";
        }
        int len = WideCharToMultiByte(CP_UTF8, 0, panel.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string u(len, 0);
        WideCharToMultiByte(CP_UTF8, 0, panel.c_str(), -1, u.data(), len, nullptr, nullptr);
        printf("--- Muestra %d ---\n%s", i + 1, u.c_str());
        if (i == 4) {
            std::wstring tip = BuildTooltip(m, st);
            len = WideCharToMultiByte(CP_UTF8, 0, tip.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string t(len, 0);
            WideCharToMultiByte(CP_UTF8, 0, tip.c_str(), -1, t.data(), len, nullptr, nullptr);
            printf("--- Tooltip ---\n%s\n", t.c_str());
        }
        fflush(stdout);
    }
    CloseSamplers();
    Gdiplus::GdiplusShutdown(token);
    return 0;
}
