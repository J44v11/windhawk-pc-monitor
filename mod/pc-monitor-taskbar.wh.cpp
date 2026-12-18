// ==WindhawkMod==
// @id              pc-monitor-taskbar
// @name            Monitor del PC en la barra de tareas
// @description     Muestra en la barra de tareas el uso y la temperatura de CPU y GPU, la RAM y la velocidad de red.
// @version         1.1.0
// @author          Javier
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lgdiplus -lshell32 -lcomctl32 -luser32 -lgdi32 -ladvapi32 -lpdh -liphlpapi -ldxgi -lwinhttp
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Monitor del PC en la barra de tareas

![Barra con temperaturas](https://raw.githubusercontent.com/J44v11/windhawk-pc-monitor/main/docs/captura-barra-temperaturas.png)

Muestra un panel compacto en la barra de tareas, por ejemplo:

    CPU 12% · RAM 48% · GPU 20%
    ↓1,2 MB/s ↑0,1 MB/s

- **CPU**: uso total del procesador.
- **RAM**: memoria en uso.
- **GPU**: uso de la tarjeta grafica que mas esta trabajando (sirve para
  NVIDIA, AMD e Intel: usa los contadores "GPU Engine" de Windows, los mismos
  que el Administrador de tareas).
- **Red**: velocidad de descarga (↓) y subida (↑) de todas las conexiones.
- **Temperaturas** (opcional): la de la CPU la da LibreHardwareMonitor (que
  debe estar abierto; se lee solo desde este PC, 127.0.0.1). La de la GPU
  NVIDIA la da su controlador, y solo cuando la tarjeta ya esta en uso, para
  no despertarla. Colores: verde (< 70 °C), ambar (< 85 °C), rojo (>= 85 °C).

Colores de CPU, RAM y GPU: verde (< 60 %), ambar (< 85 %), rojo (>= 85 %).
Al pasar el raton se ve el detalle (modelo de CPU, GB de RAM, cada tarjeta
grafica con su memoria de video, etc.).

Por defecto se coloca justo a la derecha del panel "AI Usage" si esta activo;
si no, a la izquierda de la barra.

Este mod **no se conecta a internet**. Uso, RAM y red se leen de Windows;
la temperatura de la CPU, de LibreHardwareMonitor en este mismo PC.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- showCpu: true
  $name: Mostrar CPU
- showRam: true
  $name: Mostrar RAM
- showGpu: true
  $name: Mostrar GPU
- showNetwork: true
  $name: Mostrar red (descarga / subida)
- showTemps: true
  $name: Mostrar temperaturas
  $description: CPU con LibreHardwareMonitor abierto; GPU NVIDIA solo cuando esta en uso.
- lhmPort: 8085
  $name: Puerto de LibreHardwareMonitor (solo 127.0.0.1)
- refreshSeconds: 2
  $name: Intervalo de refresco (segundos)
- layout: twoLines
  $name: Distribucion
  $options:
    - twoLines: Dos lineas (uso arriba, red abajo)
    - oneLine: Una sola linea
- fontSize: 11
  $name: Tamano de letra
- anchor: afterAI
  $name: Posicion
  $options:
    - afterAI: A la derecha del panel AI Usage (o a la izquierda si no esta)
    - left: Izquierda de la barra
    - center: Centro de la barra
    - right: Derecha de la barra (junto a la bandeja)
- offsetX: 8
  $name: Desplazamiento horizontal (px)
  $description: Con "A la derecha del panel AI Usage" es la separacion con ese panel. Con "Centro", positivo mueve a la derecha.
- offsetY: 0
  $name: Desplazamiento vertical (px)
- maxWidth: 260
  $name: Ancho maximo (px)
- showBackground: true
  $name: Fondo oscuro semitransparente
*/
// ==/WindhawkModSettings==

#include <windows.h>
#include <commctrl.h>
#include <dxgi.h>
#include <gdiplus.h>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-W#warnings"
#include <winsock2.h>  // Windhawk ya incluye windows.h; el aviso es inofensivo
#pragma clang diagnostic pop
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <shellapi.h>
#include <winhttp.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

// --------------------------------------------------------------------------
// Ajustes
// --------------------------------------------------------------------------

enum Anchor { kAfterAI = 0, kLeft, kCenter, kRight };

struct Settings {
    bool showCpu = true;
    bool showRam = true;
    bool showGpu = true;
    bool showNetwork = true;
    bool showTemps = true;
    int lhmPort = 8085;
    int refreshSeconds = 2;
    bool oneLine = false;
    int fontSize = 11;
    int anchor = kAfterAI;
    int offsetX = 8;
    int offsetY = 0;
    int maxWidth = 260;
    bool showBackground = true;
};

static std::mutex g_settingsMutex;
static Settings g_settings;

static int ClampInt(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static void LoadSettings() {
    Settings s;
    s.showCpu = Wh_GetIntSetting(L"showCpu") != 0;
    s.showRam = Wh_GetIntSetting(L"showRam") != 0;
    s.showGpu = Wh_GetIntSetting(L"showGpu") != 0;
    s.showNetwork = Wh_GetIntSetting(L"showNetwork") != 0;
    s.showTemps = Wh_GetIntSetting(L"showTemps") != 0;
    s.lhmPort = ClampInt(Wh_GetIntSetting(L"lhmPort"), 1, 65535);
    s.refreshSeconds = ClampInt(Wh_GetIntSetting(L"refreshSeconds"), 1, 60);

    PCWSTR layout = Wh_GetStringSetting(L"layout");
    s.oneLine = layout && wcscmp(layout, L"oneLine") == 0;
    Wh_FreeStringSetting(layout);

    s.fontSize = ClampInt(Wh_GetIntSetting(L"fontSize"), 7, 24);

    PCWSTR anchor = Wh_GetStringSetting(L"anchor");
    if (anchor && wcscmp(anchor, L"left") == 0) s.anchor = kLeft;
    else if (anchor && wcscmp(anchor, L"center") == 0) s.anchor = kCenter;
    else if (anchor && wcscmp(anchor, L"right") == 0) s.anchor = kRight;
    else s.anchor = kAfterAI;
    Wh_FreeStringSetting(anchor);

    s.offsetX = ClampInt(Wh_GetIntSetting(L"offsetX"), -3000, 3000);
    s.offsetY = ClampInt(Wh_GetIntSetting(L"offsetY"), -100, 100);
    s.maxWidth = ClampInt(Wh_GetIntSetting(L"maxWidth"), 60, 800);
    s.showBackground = Wh_GetIntSetting(L"showBackground") != 0;

    std::lock_guard<std::mutex> lock(g_settingsMutex);
    g_settings = s;
}

static Settings GetSettings() {
    std::lock_guard<std::mutex> lock(g_settingsMutex);
    return g_settings;
}

// --------------------------------------------------------------------------
// Lectura de metricas (todo se ejecuta en el hilo de la ventana)
// --------------------------------------------------------------------------

struct GpuAdapter {
    ULONGLONG luid = 0;
    std::wstring name;
    ULONGLONG vramTotal = 0;  // memoria de video dedicada (bytes)
    bool hasUtil = false;
    double util = 0;
    bool hasMem = false;
    ULONGLONG vramUsed = 0;
    bool active = false;   // algun proceso la esta usando (no esta dormida)
    bool hasTemp = false;  // temperatura leida (solo NVIDIA)
    double temp = 0;
};

struct Metrics {
    bool cpuOk = false;
    double cpu = 0;
    bool ramOk = false;
    double ramPct = 0;
    ULONGLONG ramUsed = 0, ramTotal = 0;
    bool gpuOk = false;
    double gpu = 0;
    std::vector<GpuAdapter> gpus;
    bool netOk = false;
    double down = 0, up = 0;  // bytes por segundo
    bool cpuTempOk = false;
    double cpuTemp = 0;
    std::wstring cpuTempName;  // sensor usado (p. ej. "CPU Package")
    bool hasNvml = false;      // hay controlador NVIDIA para leer la GPU
};

// ---- CPU (GetSystemTimes) ----

static bool g_cpuHave = false;
static ULONGLONG g_cpuIdle = 0, g_cpuTotal = 0;
static std::wstring g_cpuName;
static int g_cpuThreads = 0;

static ULONGLONG FtToU64(const FILETIME& ft) {
    return ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
}

static bool SampleCpu(double& out) {
    FILETIME idle, kernel, user;
    if (!GetSystemTimes(&idle, &kernel, &user)) return false;
    ULONGLONG i = FtToU64(idle);
    ULONGLONG t = FtToU64(kernel) + FtToU64(user);  // kernel incluye idle
    bool ok = false;
    if (g_cpuHave && t > g_cpuTotal) {
        double dt = (double)(t - g_cpuTotal);
        double di = (double)(i - g_cpuIdle);
        out = (1.0 - di / dt) * 100.0;
        if (out < 0) out = 0;
        if (out > 100) out = 100;
        ok = true;
    }
    g_cpuIdle = i;
    g_cpuTotal = t;
    g_cpuHave = true;
    return ok;
}

static void LoadCpuInfo() {
    wchar_t buf[256] = {};
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                     L"ProcessorNameString", RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS) {
        std::wstring s = buf;
        size_t a = s.find_first_not_of(L' ');
        size_t b = s.find_last_not_of(L' ');
        g_cpuName = (a == std::wstring::npos) ? L"" : s.substr(a, b - a + 1);
    }
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    g_cpuThreads = (int)si.dwNumberOfProcessors;
}

// ---- RAM ----

static bool SampleRam(Metrics& m) {
    MEMORYSTATUSEX ms{sizeof(ms)};
    if (!GlobalMemoryStatusEx(&ms) || ms.ullTotalPhys == 0) return false;
    m.ramTotal = ms.ullTotalPhys;
    m.ramUsed = ms.ullTotalPhys - ms.ullAvailPhys;
    m.ramPct = (double)m.ramUsed * 100.0 / (double)m.ramTotal;
    return true;
}

// ---- GPU (contadores "GPU Engine" y "GPU Adapter Memory") ----

static PDH_HQUERY g_gpuQuery = nullptr;
static PDH_HCOUNTER g_gpuEngine = nullptr;
static PDH_HCOUNTER g_gpuMem = nullptr;
static std::vector<GpuAdapter> g_adapters;  // tarjetas reales detectadas con DXGI
static ULONGLONG g_gpuQueryTick = 0;

static ULONGLONG LuidKey(DWORD high, DWORD low) {
    return ((ULONGLONG)high << 32) | low;
}

static bool ParseLuid(const wchar_t* s, ULONGLONG& key) {
    const wchar_t* p = wcsstr(s, L"luid_0x");
    if (!p) return false;
    unsigned int hi = 0, lo = 0;
    if (swscanf(p, L"luid_0x%x_0x%x", &hi, &lo) != 2) return false;
    key = LuidKey(hi, lo);
    return true;
}

static void LoadAdapters() {
    g_adapters.clear();
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&factory)) || !factory) return;
    for (UINT i = 0;; i++) {
        IDXGIAdapter1* adapter = nullptr;
        if (factory->EnumAdapters1(i, &adapter) == DXGI_ERROR_NOT_FOUND) break;
        if (!adapter) break;
        DXGI_ADAPTER_DESC1 d{};
        if (SUCCEEDED(adapter->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
            GpuAdapter a;
            a.luid = LuidKey((DWORD)d.AdapterLuid.HighPart, d.AdapterLuid.LowPart);
            a.name = d.Description;
            a.vramTotal = d.DedicatedVideoMemory;
            bool dup = false;
            for (auto& x : g_adapters)
                if (x.luid == a.luid) dup = true;
            if (!dup) g_adapters.push_back(a);
        }
        adapter->Release();
    }
    factory->Release();
}

static void CloseGpuQuery() {
    if (g_gpuQuery) PdhCloseQuery(g_gpuQuery);
    g_gpuQuery = nullptr;
    g_gpuEngine = nullptr;
    g_gpuMem = nullptr;
}

static void OpenGpuQuery() {
    CloseGpuQuery();
    if (PdhOpenQueryW(nullptr, 0, &g_gpuQuery) != ERROR_SUCCESS) {
        g_gpuQuery = nullptr;
        return;
    }
    // Nombres en ingles: funcionan aunque Windows este en espanol.
    if (PdhAddEnglishCounterW(g_gpuQuery, L"\\GPU Engine(*)\\Utilization Percentage", 0, &g_gpuEngine) !=
        ERROR_SUCCESS)
        g_gpuEngine = nullptr;
    if (PdhAddEnglishCounterW(g_gpuQuery, L"\\GPU Adapter Memory(*)\\Dedicated Usage", 0, &g_gpuMem) !=
        ERROR_SUCCESS)
        g_gpuMem = nullptr;
    if (!g_gpuEngine && !g_gpuMem) {
        CloseGpuQuery();
        return;
    }
    PdhCollectQueryData(g_gpuQuery);
    g_gpuQueryTick = GetTickCount64();
}

// Devuelve los valores de un contador con comodin (*) como lista nombre/valor.
template <typename F>
static void ReadCounterArray(PDH_HCOUNTER counter, DWORD format, F&& onItem) {
    if (!counter) return;
    std::vector<BYTE> buffer;
    for (int attempt = 0; attempt < 3; attempt++) {
        DWORD bytes = (DWORD)buffer.size(), count = 0;
        PDH_STATUS st = PdhGetFormattedCounterArrayW(
            counter, format, &bytes, &count,
            buffer.empty() ? nullptr : (PPDH_FMT_COUNTERVALUE_ITEM_W)buffer.data());
        if (st == (PDH_STATUS)PDH_MORE_DATA) {
            buffer.resize(bytes + 1024);
            continue;
        }
        if (st != ERROR_SUCCESS) return;
        auto* items = (PPDH_FMT_COUNTERVALUE_ITEM_W)buffer.data();
        for (DWORD i = 0; i < count; i++) {
            DWORD cs = items[i].FmtValue.CStatus;
            if (cs != PDH_CSTATUS_VALID_DATA && cs != PDH_CSTATUS_NEW_DATA) continue;
            if (items[i].szName) onItem(items[i].szName, items[i].FmtValue);
        }
        return;
    }
}

static void SampleGpu(Metrics& m) {
    // Se reabre la consulta cada 10 minutos para que aparezcan procesos nuevos
    // si el sistema no los anade solo (es barato).
    if (g_gpuQuery && GetTickCount64() - g_gpuQueryTick > 10 * 60 * 1000) OpenGpuQuery();
    if (!g_gpuQuery) {
        static ULONGLONG lastTry = 0;
        if (GetTickCount64() - lastTry < 60 * 1000) return;
        lastTry = GetTickCount64();
        OpenGpuQuery();
        return;
    }
    if (PdhCollectQueryData(g_gpuQuery) != ERROR_SUCCESS) return;

    // Igual que el Administrador de tareas: se suma el uso de todos los
    // procesos por tipo de motor (3D, Copy, Video Decode...) y el uso de la
    // tarjeta es el del motor mas ocupado.
    std::map<std::pair<ULONGLONG, std::wstring>, double> perEngine;
    ReadCounterArray(g_gpuEngine, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100,
                     [&](const wchar_t* name, const PDH_FMT_COUNTERVALUE& v) {
                         ULONGLONG key;
                         if (!ParseLuid(name, key)) return;
                         const wchar_t* e = wcsstr(name, L"engtype_");
                         std::wstring eng = e ? e + 8 : L"?";
                         perEngine[{key, eng}] += v.doubleValue;
                     });
    std::map<ULONGLONG, double> perAdapter;
    std::map<ULONGLONG, bool> activeLuids;
    for (auto& kv : perEngine) activeLuids[kv.first.first] = true;
    for (auto& kv : perEngine) {
        double& cur = perAdapter[kv.first.first];
        if (kv.second > cur) cur = kv.second;
    }
    std::map<ULONGLONG, ULONGLONG> memUsed;
    ReadCounterArray(g_gpuMem, PDH_FMT_LARGE, [&](const wchar_t* name, const PDH_FMT_COUNTERVALUE& v) {
        ULONGLONG key;
        if (ParseLuid(name, key) && v.largeValue >= 0) memUsed[key] += (ULONGLONG)v.largeValue;
    });

    std::vector<GpuAdapter> list = g_adapters;
    if (list.empty()) {
        // Sin DXGI: se muestran las tarjetas tal como las da el contador.
        int n = 1;
        for (auto& kv : perAdapter) {
            GpuAdapter a;
            a.luid = kv.first;
            a.name = L"GPU " + std::to_wstring(n++);
            list.push_back(a);
        }
    }
    for (auto& a : list) {
        a.active = activeLuids.count(a.luid) > 0;
        auto it = perAdapter.find(a.luid);
        if (it != perAdapter.end()) {
            a.hasUtil = true;
            a.util = it->second > 100 ? 100 : it->second;
        } else if (!perEngine.empty()) {
            // La tarjeta existe pero no tiene ningun proceso: esta en reposo.
            a.hasUtil = true;
            a.util = 0;
        }
        auto mt = memUsed.find(a.luid);
        if (mt != memUsed.end()) {
            a.hasMem = true;
            a.vramUsed = mt->second;
        }
        if (a.hasUtil) {
            if (!m.gpuOk || a.util > m.gpu) m.gpu = a.util;
            m.gpuOk = true;
        }
    }
    m.gpus = std::move(list);
}

// ---- Red (GetIfTable2) ----

static bool g_netHave = false;
static ULONG64 g_netIn = 0, g_netOut = 0;
static ULONGLONG g_netTick = 0;

static bool SampleNet(double& down, double& up) {
    PMIB_IF_TABLE2 table = nullptr;
    if (GetIfTable2(&table) != NO_ERROR || !table) return false;
    ULONG64 in = 0, out = 0;
    for (ULONG i = 0; i < table->NumEntries; i++) {
        const MIB_IF_ROW2& r = table->Table[i];
        // Solo adaptadores fisicos conectados (Wi-Fi, Ethernet...), sin los
        // filtros que Windows anade encima (contarian el trafico dos veces).
        if (!r.InterfaceAndOperStatusFlags.HardwareInterface) continue;
        if (r.InterfaceAndOperStatusFlags.FilterInterface) continue;
        if (r.OperStatus != IfOperStatusUp) continue;
        if (r.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        in += r.InOctets;
        out += r.OutOctets;
    }
    FreeMibTable(table);
    ULONGLONG now = GetTickCount64();
    bool ok = false;
    if (g_netHave && now > g_netTick) {
        double secs = (now - g_netTick) / 1000.0;
        down = in >= g_netIn ? (in - g_netIn) / secs : 0;
        up = out >= g_netOut ? (out - g_netOut) / secs : 0;
        ok = true;
    }
    g_netIn = in;
    g_netOut = out;
    g_netTick = now;
    g_netHave = true;
    return ok;
}

// ---- Lector JSON minimo (para data.json de LibreHardwareMonitor) ----

struct JVal {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    bool b = false;
    double n = 0;
    std::wstring s;
    std::vector<JVal> arr;
    std::vector<std::pair<std::wstring, JVal>> obj;

    const JVal* Get(const wchar_t* key) const {
        if (type != Obj) return nullptr;
        for (auto& kv : obj)
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    std::wstring StrOr(const wchar_t* key) const {
        const JVal* v = Get(key);
        return (v && v->type == Str) ? v->s : std::wstring();
    }
};

class JParser {
   public:
    JParser(const wchar_t* b, const wchar_t* e) : p(b), end(e) {}
    bool Parse(JVal& out) { return Value(out, 0); }

   private:
    const wchar_t* p;
    const wchar_t* end;

    void Ws() {
        while (p < end && (*p == L' ' || *p == L'\t' || *p == L'\r' || *p == L'\n' || *p == 0xFEFF)) p++;
    }
    bool Lit(const wchar_t* lit) {
        size_t n = wcslen(lit);
        if ((size_t)(end - p) < n || wcsncmp(p, lit, n) != 0) return false;
        p += n;
        return true;
    }
    bool String(std::wstring& out) {
        if (p >= end || *p != L'"') return false;
        p++;
        while (p < end && *p != L'"') {
            if (*p == L'\\') {
                p++;
                if (p >= end) return false;
                switch (*p) {
                    case L'n': out += L'\n'; break;
                    case L't': out += L'\t'; break;
                    case L'r': out += L'\r'; break;
                    case L'b': out += L'\b'; break;
                    case L'f': out += L'\f'; break;
                    case L'u': {
                        if (end - p < 5) return false;
                        wchar_t buf[5] = {p[1], p[2], p[3], p[4], 0};
                        out += (wchar_t)wcstoul(buf, nullptr, 16);
                        p += 4;
                        break;
                    }
                    default: out += *p; break;
                }
                p++;
            } else {
                out += *p++;
            }
        }
        if (p >= end) return false;
        p++;
        return true;
    }
    bool Value(JVal& v, int depth) {
        if (depth > 64) return false;
        Ws();
        if (p >= end) return false;
        wchar_t c = *p;
        if (c == L'{') {
            v.type = JVal::Obj;
            p++;
            Ws();
            if (p < end && *p == L'}') { p++; return true; }
            while (true) {
                Ws();
                std::wstring key;
                if (!String(key)) return false;
                Ws();
                if (p >= end || *p != L':') return false;
                p++;
                JVal child;
                if (!Value(child, depth + 1)) return false;
                v.obj.emplace_back(std::move(key), std::move(child));
                Ws();
                if (p < end && *p == L',') { p++; continue; }
                if (p < end && *p == L'}') { p++; return true; }
                return false;
            }
        }
        if (c == L'[') {
            v.type = JVal::Arr;
            p++;
            Ws();
            if (p < end && *p == L']') { p++; return true; }
            while (true) {
                JVal child;
                if (!Value(child, depth + 1)) return false;
                v.arr.push_back(std::move(child));
                Ws();
                if (p < end && *p == L',') { p++; continue; }
                if (p < end && *p == L']') { p++; return true; }
                return false;
            }
        }
        if (c == L'"') { v.type = JVal::Str; return String(v.s); }
        if (Lit(L"true")) { v.type = JVal::Bool; v.b = true; return true; }
        if (Lit(L"false")) { v.type = JVal::Bool; v.b = false; return true; }
        if (Lit(L"null")) { v.type = JVal::Null; return true; }
        wchar_t* numEnd = nullptr;
        v.n = wcstod(p, &numEnd);
        if (numEnd == p) return false;
        v.type = JVal::Num;
        p = numEnd;
        return true;
    }
};

// ---- Temperatura de la CPU (LibreHardwareMonitor, solo desde 127.0.0.1) ----

static bool HttpGetLocal(int port, const wchar_t* path, std::string& out) {
    HINTERNET session = WinHttpOpen(L"PcMonitorTaskbar", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    WinHttpSetTimeouts(session, 500, 500, 800, 1500);
    bool ok = false;
    HINTERNET conn = WinHttpConnect(session, L"127.0.0.1", (INTERNET_PORT)port, 0);
    HINTERNET req = conn ? WinHttpOpenRequest(conn, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                              WINHTTP_DEFAULT_ACCEPT_TYPES, 0)
                         : nullptr;
    if (req && WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, nullptr)) {
        DWORD status = 0, size = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &size, WINHTTP_NO_HEADER_INDEX);
        if (status == 200) {
            ok = true;
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(req, &avail) && avail) {
                size_t old = out.size();
                if (old + avail > 4 * 1024 * 1024) { ok = false; break; }
                out.resize(old + avail);
                DWORD read = 0;
                if (!WinHttpReadData(req, &out[old], avail, &read)) { ok = false; break; }
                out.resize(old + read);
            }
        }
    }
    if (req) WinHttpCloseHandle(req);
    if (conn) WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return ok;
}

// "66,0 °C" -> 66.0
static bool ParseSensorNumber(const std::wstring& s, double& out) {
    std::wstring t = s;
    for (auto& c : t)
        if (c == L',') c = L'.';
    wchar_t* e = nullptr;
    out = wcstod(t.c_str(), &e);
    return e != t.c_str();
}

static void FindCpuTemps(const JVal& node, std::vector<std::pair<std::wstring, double>>& out) {
    if (node.type != JVal::Obj) return;
    std::wstring id = node.StrOr(L"SensorId");
    if (node.StrOr(L"Type") == L"Temperature" && id.find(L"cpu/") != std::wstring::npos) {
        std::wstring name = node.StrOr(L"Text");
        double v;
        // "Distance to TjMax" no es una temperatura real, es lo que falta hasta el limite.
        if (name.find(L"Distance") == std::wstring::npos && ParseSensorNumber(node.StrOr(L"Value"), v) && v > 0 &&
            v < 150)
            out.push_back({name, v});
    }
    const JVal* kids = node.Get(L"Children");
    if (kids && kids->type == JVal::Arr)
        for (auto& k : kids->arr) FindCpuTemps(k, out);
}

static ULONGLONG g_lhmRetryAt = 0;

static void SampleCpuTemp(Metrics& m, int port) {
    if (GetTickCount64() < g_lhmRetryAt) return;
    std::string body;
    if (!HttpGetLocal(port, L"/data.json", body)) {
        g_lhmRetryAt = GetTickCount64() + 15 * 1000;  // no esta abierto: reintentar en 15 s
        return;
    }
    int wlen = MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), nullptr, 0);
    if (wlen <= 0) return;
    std::wstring text(wlen, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, body.data(), (int)body.size(), text.data(), wlen);
    JVal root;
    JParser parser(text.data(), text.data() + text.size());
    if (!parser.Parse(root)) return;
    std::vector<std::pair<std::wstring, double>> temps;
    FindCpuTemps(root, temps);
    if (temps.empty()) return;
    // Preferencia: paquete de Intel, Tctl/Tdie de AMD, nucleo mas caliente, y si no la mas alta.
    const wchar_t* prefs[] = {L"CPU Package", L"Core (Tctl/Tdie)", L"Core (Tctl)", L"Core Max"};
    for (auto pref : prefs)
        for (auto& t : temps)
            if (t.first == pref) {
                m.cpuTempOk = true;
                m.cpuTemp = t.second;
                m.cpuTempName = t.first;
                return;
            }
    for (auto& t : temps)
        if (!m.cpuTempOk || t.second > m.cpuTemp) {
            m.cpuTempOk = true;
            m.cpuTemp = t.second;
            m.cpuTempName = t.first;
        }
}

// ---- Temperatura de la GPU NVIDIA (nvml.dll del controlador) ----

typedef int (*nvmlInit_t)();
typedef int (*nvmlShutdown_t)();
typedef int (*nvmlDeviceGetCount_t)(unsigned int*);
typedef int (*nvmlDeviceGetHandleByIndex_t)(unsigned int, void**);
typedef int (*nvmlDeviceGetName_t)(void*, char*, unsigned int);
typedef int (*nvmlDeviceGetTemperature_t)(void*, int, unsigned int*);

static HMODULE g_nvml = nullptr;
static bool g_nvmlTried = false;
static bool g_nvmlInit = false;
static nvmlInit_t p_nvmlInit;
static nvmlShutdown_t p_nvmlShutdown;
static nvmlDeviceGetCount_t p_nvmlDeviceGetCount;
static nvmlDeviceGetHandleByIndex_t p_nvmlDeviceGetHandleByIndex;
static nvmlDeviceGetName_t p_nvmlDeviceGetName;
static nvmlDeviceGetTemperature_t p_nvmlDeviceGetTemperature;

static bool LoadNvml() {
    if (g_nvmlTried) return g_nvml != nullptr;
    g_nvmlTried = true;
    g_nvml = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!g_nvml) return false;
    p_nvmlInit = (nvmlInit_t)GetProcAddress(g_nvml, "nvmlInit_v2");
    p_nvmlShutdown = (nvmlShutdown_t)GetProcAddress(g_nvml, "nvmlShutdown");
    p_nvmlDeviceGetCount = (nvmlDeviceGetCount_t)GetProcAddress(g_nvml, "nvmlDeviceGetCount_v2");
    p_nvmlDeviceGetHandleByIndex =
        (nvmlDeviceGetHandleByIndex_t)GetProcAddress(g_nvml, "nvmlDeviceGetHandleByIndex_v2");
    p_nvmlDeviceGetName = (nvmlDeviceGetName_t)GetProcAddress(g_nvml, "nvmlDeviceGetName");
    p_nvmlDeviceGetTemperature = (nvmlDeviceGetTemperature_t)GetProcAddress(g_nvml, "nvmlDeviceGetTemperature");
    if (!p_nvmlInit || !p_nvmlShutdown || !p_nvmlDeviceGetCount || !p_nvmlDeviceGetHandleByIndex ||
        !p_nvmlDeviceGetName || !p_nvmlDeviceGetTemperature) {
        FreeLibrary(g_nvml);
        g_nvml = nullptr;
        return false;
    }
    return true;
}

static void StopNvml() {
    if (g_nvmlInit) p_nvmlShutdown();
    g_nvmlInit = false;
}

static void UnloadNvml() {
    StopNvml();
    if (g_nvml) FreeLibrary(g_nvml);
    g_nvml = nullptr;
    g_nvmlTried = false;
}

static void SampleGpuTemp(Metrics& m) {
    bool anyActiveNvidia = false;
    for (auto& a : m.gpus)
        if (a.active && a.name.find(L"NVIDIA") != std::wstring::npos) anyActiveNvidia = true;
    if (!LoadNvml()) return;
    m.hasNvml = true;
    // Si la NVIDIA no la usa nadie esta dormida: no se le pregunta para no
    // despertarla (en un portatil gastaria bateria).
    if (!anyActiveNvidia) {
        StopNvml();
        return;
    }
    if (!g_nvmlInit) g_nvmlInit = p_nvmlInit() == 0;
    if (!g_nvmlInit) return;
    unsigned int count = 0;
    if (p_nvmlDeviceGetCount(&count) != 0) return;
    for (unsigned int i = 0; i < count; i++) {
        void* dev = nullptr;
        char name[96] = {};
        unsigned int t = 0;
        if (p_nvmlDeviceGetHandleByIndex(i, &dev) != 0 || p_nvmlDeviceGetName(dev, name, sizeof(name)) != 0 ||
            p_nvmlDeviceGetTemperature(dev, 0 /* GPU */, &t) != 0)
            continue;
        wchar_t wname[96] = {};
        MultiByteToWideChar(CP_UTF8, 0, name, -1, wname, 96);
        for (auto& a : m.gpus)
            if (a.active && a.name == wname) {
                a.hasTemp = true;
                a.temp = t;
            }
    }
}

// ---- Conjunto ----

static void InitSamplers() {
    LoadCpuInfo();
    LoadAdapters();
    OpenGpuQuery();
    double d1, d2;
    SampleCpu(d1);
    SampleNet(d1, d2);
}

static void CloseSamplers() {
    CloseGpuQuery();
    UnloadNvml();
    g_cpuHave = false;
    g_netHave = false;
}

static Metrics SampleAll(const Settings& st) {
    Metrics m;
    m.cpuOk = SampleCpu(m.cpu);
    m.ramOk = SampleRam(m);
    if (st.showGpu) SampleGpu(m);
    m.netOk = SampleNet(m.down, m.up);
    if (st.showTemps) {
        if (st.showCpu) SampleCpuTemp(m, st.lhmPort);
        if (st.showGpu) SampleGpuTemp(m);
    }
    return m;
}

// --------------------------------------------------------------------------
// Formato de texto
// --------------------------------------------------------------------------

static std::wstring Decimal(double v, int decimals) {
    wchar_t buf[32];
    swprintf(buf, 32, decimals == 0 ? L"%.0f" : L"%.1f", v);
    std::wstring s = buf;
    for (auto& c : s)
        if (c == L'.') c = L',';
    return s;
}

static std::wstring FormatPercent(double p) {
    return std::to_wstring((int)std::lround(p)) + L"%";
}

static std::wstring FormatRate(double bytesPerSec) {
    if (bytesPerSec < 1000.0 * 1024) return Decimal(bytesPerSec / 1024.0, 0) + L" KB/s";
    if (bytesPerSec < 100.0 * 1024 * 1024) return Decimal(bytesPerSec / (1024.0 * 1024), 1) + L" MB/s";
    return Decimal(bytesPerSec / (1024.0 * 1024), 0) + L" MB/s";
}

static std::wstring FormatGB(ULONGLONG bytes) {
    return Decimal(bytes / (1024.0 * 1024 * 1024), 1) + L" GB";
}

struct Segment {
    std::wstring text;
    Gdiplus::Color color;
};
typedef std::vector<Segment> Line;

static const Gdiplus::Color kNeutral(255, 225, 225, 225);
static const Gdiplus::Color kSeparator(255, 140, 140, 140);
static const Gdiplus::Color kNoData(255, 150, 150, 150);

static Gdiplus::Color UsageColor(double pct) {
    if (pct < 60) return Gdiplus::Color(255, 74, 222, 128);  // verde
    if (pct < 85) return Gdiplus::Color(255, 251, 191, 36);  // ambar
    return Gdiplus::Color(255, 248, 113, 113);               // rojo
}

static Gdiplus::Color TempColor(double t) {
    if (t < 70) return Gdiplus::Color(255, 74, 222, 128);  // verde
    if (t < 85) return Gdiplus::Color(255, 251, 191, 36);  // ambar
    return Gdiplus::Color(255, 248, 113, 113);             // rojo
}

static std::wstring FormatTemp(double t) {
    return std::to_wstring((int)std::lround(t)) + L"°";
}

// Temperatura de la GPU a mostrar: la de la tarjeta que la tenga (NVIDIA activa).
static bool GpuTemp(const Metrics& m, double& t) {
    bool ok = false;
    for (auto& a : m.gpus)
        if (a.hasTemp && (!ok || a.temp > t)) {
            t = a.temp;
            ok = true;
        }
    return ok;
}

static std::vector<Line> BuildLines(const Metrics& m, const Settings& st) {
    Line usage;
    auto addPct = [&](const wchar_t* label, bool ok, double v) {
        if (!usage.empty()) usage.push_back({L" · ", kSeparator});
        if (ok) usage.push_back({std::wstring(label) + L" " + FormatPercent(v), UsageColor(v)});
        else usage.push_back({std::wstring(label) + L" N/D", kNoData});
    };
    auto addTemp = [&](bool ok, double t) {
        if (st.showTemps && ok) usage.push_back({L" " + FormatTemp(t), TempColor(t)});
    };
    double gpuTemp = 0;
    bool gpuTempOk = GpuTemp(m, gpuTemp);
    if (st.showCpu) {
        addPct(L"CPU", m.cpuOk, m.cpu);
        addTemp(m.cpuTempOk, m.cpuTemp);
    }
    if (st.showRam) addPct(L"RAM", m.ramOk, m.ramPct);
    if (st.showGpu) {
        addPct(L"GPU", m.gpuOk, m.gpu);
        addTemp(gpuTempOk, gpuTemp);
    }

    Line net;
    if (st.showNetwork) {
        if (m.netOk) {
            net.push_back({L"↓" + FormatRate(m.down), kNeutral});
            net.push_back({L"  ", kSeparator});
            net.push_back({L"↑" + FormatRate(m.up), kNeutral});
        } else {
            net.push_back({L"Red …", kNoData});
        }
    }

    std::vector<Line> lines;
    if (st.oneLine) {
        Line all = usage;
        if (!all.empty() && !net.empty()) all.push_back({L"  ", kSeparator});
        all.insert(all.end(), net.begin(), net.end());
        if (!all.empty()) lines.push_back(all);
    } else {
        if (!usage.empty()) lines.push_back(usage);
        if (!net.empty()) lines.push_back(net);
    }
    return lines;
}

static std::wstring BuildTooltip(const Metrics& m, const Settings& st) {
    std::wstring t;
    if (st.showCpu) {
        t += L"CPU: " + (m.cpuOk ? FormatPercent(m.cpu) : std::wstring(L"N/D"));
        if (!g_cpuName.empty()) t += L"\n  " + g_cpuName;
        if (g_cpuThreads > 0) t += L" (" + std::to_wstring(g_cpuThreads) + L" hilos)";
        if (st.showTemps) {
            if (m.cpuTempOk) t += L"\n  Temperatura: " + Decimal(m.cpuTemp, 0) + L" °C (" + m.cpuTempName + L")";
            else t += L"\n  Temperatura: N/D (LibreHardwareMonitor no responde)";
        }
        t += L"\n";
    }
    if (st.showRam) {
        t += L"RAM: " + (m.ramOk ? FormatPercent(m.ramPct) : std::wstring(L"N/D"));
        if (m.ramOk) t += L" · " + FormatGB(m.ramUsed) + L" de " + FormatGB(m.ramTotal) + L" en uso";
        t += L"\n";
    }
    if (st.showGpu) {
        t += L"GPU: " + (m.gpuOk ? FormatPercent(m.gpu) + L" (la mas ocupada)" : std::wstring(L"N/D"));
        t += L"\n";
        for (auto& a : m.gpus) {
            t += L"  " + a.name + L": " + (a.hasUtil ? FormatPercent(a.util) : std::wstring(L"N/D"));
            // La memoria de las graficas integradas es compartida con la RAM:
            // solo se muestra la de las tarjetas con memoria propia.
            if (a.hasMem && a.vramTotal >= 512ULL * 1024 * 1024)
                t += L" · VRAM " + FormatGB(a.vramUsed) + L" de " + FormatGB(a.vramTotal);
            if (st.showTemps && m.hasNvml && a.name.find(L"NVIDIA") != std::wstring::npos) {
                if (a.hasTemp) t += L" · " + Decimal(a.temp, 0) + L" °C";
                else if (!a.active) t += L" · en reposo";
            }
            t += L"\n";
        }
    }
    if (st.showNetwork) {
        t += L"Red: ";
        if (m.netOk) t += L"descarga " + FormatRate(m.down) + L" · subida " + FormatRate(m.up);
        else t += L"midiendo…";
        t += L"\n";
    }
    t += L"Se actualiza cada " + std::to_wstring(st.refreshSeconds) + L" s";
    return t;
}

// --------------------------------------------------------------------------
// Ventana y dibujo
// --------------------------------------------------------------------------

#ifndef PCMON_NO_UI

#define WM_APP_SETTINGS (WM_APP + 1)
#define TIMER_REFRESH 1
#define TIMER_POSITION 2

extern "C" IMAGE_DOS_HEADER __ImageBase;
static const wchar_t kClassName[] = L"WindhawkPcMonitorTaskbar";
static const wchar_t kAIClassName[] = L"WindhawkAIUsageTaskbar";

static HANDLE g_thread = nullptr;
static std::atomic<HWND> g_hwnd{nullptr};
static ULONG_PTR g_gdiplusToken = 0;
static HWND g_tooltip = nullptr;
static std::wstring g_tooltipText;
static std::vector<Line> g_lines;
static HWND g_lastOwner = nullptr;

static HWND FindTaskbar() {
    return FindWindowW(L"Shell_TrayWnd", nullptr);
}

static bool ShouldHide(HWND taskbar, const RECT& tb) {
    if (!taskbar || !IsWindowVisible(taskbar)) return true;
    HMONITOR mon = MonitorFromWindow(taskbar, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    // Barra oculta automaticamente (casi fuera de la pantalla).
    RECT vis;
    if (!IntersectRect(&vis, &tb, &mi.rcMonitor)) return true;
    if ((vis.bottom - vis.top) < (tb.bottom - tb.top) / 2 && (vis.right - vis.left) == (tb.right - tb.left))
        return true;
    // Aplicacion a pantalla completa (juegos, videos, presentaciones).
    QUERY_USER_NOTIFICATION_STATE state;
    if (SUCCEEDED(SHQueryUserNotificationState(&state)) &&
        (state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE))
        return true;
    HWND fg = GetForegroundWindow();
    if (fg && fg != taskbar && IsWindowVisible(fg) && !IsIconic(fg)) {
        wchar_t cls[64] = {};
        GetClassNameW(fg, cls, 64);
        bool shell = !wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd") ||
                     !wcscmp(cls, L"Shell_SecondaryTrayWnd") || !wcscmp(cls, kClassName) ||
                     !wcscmp(cls, kAIClassName);
        RECT fr;
        if (!shell && MonitorFromWindow(fg, MONITOR_DEFAULTTONULL) == mon && GetWindowRect(fg, &fr) &&
            fr.left <= mi.rcMonitor.left && fr.top <= mi.rcMonitor.top && fr.right >= mi.rcMonitor.right &&
            fr.bottom >= mi.rcMonitor.bottom)
            return true;
    }
    return false;
}

static void Redraw(HWND hwnd) {
    Settings st = GetSettings();
    HWND taskbar = FindTaskbar();
    RECT tb{};
    if (!taskbar || !GetWindowRect(taskbar, &tb) || ShouldHide(taskbar, tb) || g_lines.empty()) {
        ShowWindow(hwnd, SW_HIDE);
        return;
    }

    if (taskbar != g_lastOwner) {
        SetWindowLongPtrW(hwnd, GWLP_HWNDPARENT, (LONG_PTR)taskbar);
        g_lastOwner = taskbar;
    }

    UINT dpi = GetDpiForWindow(taskbar);
    if (!dpi) dpi = 96;
    float scale = dpi / 96.0f;
    int tbH = tb.bottom - tb.top;

    Gdiplus::FontFamily family(L"Segoe UI");
    Gdiplus::Font font(&family, st.fontSize * scale, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::StringFormat fmt(Gdiplus::StringFormat::GenericTypographic());
    fmt.SetFormatFlags(fmt.GetFormatFlags() | Gdiplus::StringFormatFlagsNoWrap |
                       Gdiplus::StringFormatFlagsMeasureTrailingSpaces);

    // Medir cada trozo de texto.
    std::vector<std::vector<float>> widths(g_lines.size());
    float textW = 0, lineH = 0;
    {
        HDC screen = GetDC(nullptr);
        Gdiplus::Graphics g(screen);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        for (size_t i = 0; i < g_lines.size(); i++) {
            float lw = 0;
            for (auto& seg : g_lines[i]) {
                Gdiplus::RectF box;
                g.MeasureString(seg.text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &fmt, &box);
                widths[i].push_back(box.Width);
                lw += box.Width;
                if (box.Height > lineH) lineH = box.Height;
            }
            if (lw > textW) textW = lw;
        }
        ReleaseDC(nullptr, screen);
    }

    float padX = 8 * scale, padY = 3 * scale, gap = 1 * scale;
    int maxW = (int)(st.maxWidth * scale);
    int w = (int)std::ceil(textW + padX * 2);
    if (w > maxW) w = maxW;
    int h = (int)std::ceil(lineH * g_lines.size() + gap * (g_lines.size() - 1) + padY * 2);
    if (h > tbH - 2) h = tbH - 2;
    if (h < 8) h = 8;

    int x;
    int anchor = st.anchor;
    if (anchor == kAfterAI) {
        HWND ai = FindWindowW(kAIClassName, nullptr);
        RECT ar;
        if (ai && IsWindowVisible(ai) && GetWindowRect(ai, &ar) && ar.right > ar.left &&
            ar.top < tb.bottom && ar.bottom > tb.top) {
            x = ar.right + (int)(st.offsetX * scale);
        } else {
            x = tb.left + (int)(12 * scale);
        }
    } else if (anchor == kLeft) {
        x = tb.left + (int)(st.offsetX * scale);
    } else if (anchor == kRight) {
        x = tb.right - (int)(st.offsetX * scale) - w;
    } else {
        x = tb.left + ((tb.right - tb.left) - w) / 2 + (int)(st.offsetX * scale);
    }
    int y = tb.top + (tbH - h) / 2 + (int)(st.offsetY * scale);

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        DeleteDC(mem);
        ReleaseDC(nullptr, screen);
        return;
    }
    HGDIOBJ old = SelectObject(mem, dib);
    {
        Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Gdiplus::Graphics g(&bmp);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

        if (st.showBackground) {
            float r = 7 * scale;
            Gdiplus::GraphicsPath path;
            float W = (float)w - 1, H = (float)h - 1;
            path.AddArc(0.0f, 0.0f, r * 2, r * 2, 180, 90);
            path.AddArc(W - r * 2, 0.0f, r * 2, r * 2, 270, 90);
            path.AddArc(W - r * 2, H - r * 2, r * 2, r * 2, 0, 90);
            path.AddArc(0.0f, H - r * 2, r * 2, r * 2, 90, 90);
            path.CloseFigure();
            Gdiplus::SolidBrush bg(Gdiplus::Color(150, 16, 16, 20));
            g.FillPath(&bg, &path);
        } else {
            // Fondo casi invisible para que el raton (tooltip) funcione.
            Gdiplus::SolidBrush bg(Gdiplus::Color(1, 0, 0, 0));
            g.FillRectangle(&bg, 0, 0, w, h);
        }

        g.SetClip(Gdiplus::RectF(padX, 0, (float)w - padX * 2 + 1, (float)h));
        float totalTextH = lineH * g_lines.size() + gap * (g_lines.size() - 1);
        float ty = (h - totalTextH) / 2.0f;
        for (size_t i = 0; i < g_lines.size(); i++) {
            float tx = padX;
            for (size_t j = 0; j < g_lines[i].size(); j++) {
                const Segment& seg = g_lines[i][j];
                if (!st.showBackground) {
                    Gdiplus::SolidBrush shadow(Gdiplus::Color(170, 0, 0, 0));
                    g.DrawString(seg.text.c_str(), -1, &font, Gdiplus::PointF(tx + scale, ty + scale), &fmt,
                                 &shadow);
                }
                Gdiplus::SolidBrush brush(seg.color);
                g.DrawString(seg.text.c_str(), -1, &font, Gdiplus::PointF(tx, ty), &fmt, &brush);
                tx += widths[i][j];
            }
            ty += lineH + gap;
        }
    }

    POINT ptDst{x, y};
    SIZE size{w, h};
    POINT ptSrc{0, 0};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd, screen, &ptDst, &size, mem, &ptSrc, 0, &blend, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteObject(dib);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);

    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

static void UpdateTooltip(HWND hwnd) {
    if (!g_tooltip) return;
    TOOLINFOW ti{};
    ti.cbSize = sizeof(ti);
    ti.hwnd = hwnd;
    ti.uId = (UINT_PTR)hwnd;
    ti.lpszText = (LPWSTR)g_tooltipText.c_str();
    SendMessageW(g_tooltip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
}

static void RefreshData(HWND hwnd) {
    Settings st = GetSettings();
    Metrics m = SampleAll(st);
    g_lines = BuildLines(m, st);
    g_tooltipText = BuildTooltip(m, st);
    UpdateTooltip(hwnd);
    Redraw(hwnd);
}

static void CreateTooltip(HWND hwnd) {
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_WIN95_CLASSES};
    InitCommonControlsEx(&icc);
    g_tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd, nullptr,
                                (HINSTANCE)&__ImageBase, nullptr);
    if (!g_tooltip) return;
    TOOLINFOW ti{};
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    ti.hwnd = hwnd;
    ti.uId = (UINT_PTR)hwnd;
    ti.lpszText = (LPWSTR)L"";
    SendMessageW(g_tooltip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    SendMessageW(g_tooltip, TTM_SETMAXTIPWIDTH, 0, 600);
    SendMessageW(g_tooltip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 30000);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            CreateTooltip(hwnd);
            Settings st = GetSettings();
            SetTimer(hwnd, TIMER_REFRESH, st.refreshSeconds * 1000, nullptr);
            SetTimer(hwnd, TIMER_POSITION, 1000, nullptr);
            return 0;
        }
        case WM_TIMER:
            if (wParam == TIMER_REFRESH) RefreshData(hwnd);
            else if (wParam == TIMER_POSITION) Redraw(hwnd);
            return 0;
        case WM_APP_SETTINGS: {
            Settings st = GetSettings();
            SetTimer(hwnd, TIMER_REFRESH, st.refreshSeconds * 1000, nullptr);
            RefreshData(hwnd);
            return 0;
        }
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
        case WM_DPICHANGED:
            Redraw(hwnd);
            return 0;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, TIMER_REFRESH);
            KillTimer(hwnd, TIMER_POSITION);
            if (g_tooltip) {
                DestroyWindow(g_tooltip);
                g_tooltip = nullptr;
            }
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static DWORD WINAPI UiThread(LPVOID) {
    HINSTANCE inst = (HINSTANCE)&__ImageBase;
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    InitSamplers();

    HWND hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClassName,
                                L"PC Monitor", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
    if (!hwnd) {
        Wh_Log(L"No se pudo crear la ventana (%lu)", GetLastError());
        CloseSamplers();
        UnregisterClassW(kClassName, inst);
        return 1;
    }
    g_hwnd = hwnd;
    // Primera lectura tras un momento (CPU, GPU y red necesitan dos medidas).
    Sleep(800);
    RefreshData(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_hwnd = nullptr;
    g_lastOwner = nullptr;
    CloseSamplers();
    UnregisterClassW(kClassName, inst);
    return 0;
}

// --------------------------------------------------------------------------
// Entrada de Windhawk
// --------------------------------------------------------------------------

BOOL Wh_ModInit() {
    Wh_Log(L"PC Monitor: iniciando");
    LoadSettings();
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&g_gdiplusToken, &input, nullptr) != Gdiplus::Ok) {
        Wh_Log(L"No se pudo iniciar GDI+");
        return FALSE;
    }
    g_thread = CreateThread(nullptr, 0, UiThread, nullptr, 0, nullptr);
    return g_thread != nullptr;
}

void Wh_ModUninit() {
    Wh_Log(L"PC Monitor: cerrando");
    HWND hwnd = g_hwnd;
    if (hwnd) PostMessageW(hwnd, WM_CLOSE, 0, 0);
    if (g_thread) {
        WaitForSingleObject(g_thread, 5000);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
    if (g_gdiplusToken) {
        Gdiplus::GdiplusShutdown(g_gdiplusToken);
        g_gdiplusToken = 0;
    }
}

void Wh_ModSettingsChanged() {
    LoadSettings();
    HWND hwnd = g_hwnd;
    if (hwnd) PostMessageW(hwnd, WM_APP_SETTINGS, 0, 0);
}

#endif  // PCMON_NO_UI
