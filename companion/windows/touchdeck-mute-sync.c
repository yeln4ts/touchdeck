/*
 * TouchDeck mute sync for Windows.
 *
 * Reads the default speaker and microphone mute state every half second and writes it to the
 * TouchDeck's two USB mute indicators (the same HID output reports a host would use), so the deck
 * can show "Sound muted" / "Mic muted". Runs in the notification area, needs no admin rights and
 * no installer. Right-click the tray icon to quit.
 *
 * Build (from any OS):  zig cc -target x86_64-windows-gnu -O2 -Wl,--subsystem,windows touchdeck-mute-sync.c \
 *                         -lole32 -lsetupapi -luser32 -lshell32 -o touchdeck-mute-sync.exe
 *   or with MinGW-w64:  x86_64-w64-mingw32-gcc -O2 -mwindows touchdeck-mute-sync.c \
 *                         -lole32 -lsetupapi -luser32 -lshell32 -o touchdeck-mute-sync.exe
 */
#define UNICODE
#define _UNICODE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <setupapi.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#define TOUCHDECK_VID 0x303a
#define TOUCHDECK_PID 0x4005
#define MIC_REPORT 4      /* telephony (headset) collection: Mute LED = microphone */
#define SPEAKER_REPORT 5  /* consumer-control collection: Mute LED = speakers */
#define WM_TRAY (WM_APP + 1)
#define ID_QUIT 1

/* GUIDs defined here so the program does not depend on which ones the SDK's uuid library has. */
DEFINE_GUID(CLSID_Enumerator, 0xbcde0395, 0xe52f, 0x467c, 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e);
DEFINE_GUID(IID_Enumerator, 0xa95664d2, 0x9614, 0x4f35, 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6);
DEFINE_GUID(IID_EndpointVolume, 0x5cdf2c82, 0x841e, 0x4546, 0x97, 0x22, 0x0c, 0xf7, 0x40, 0x78, 0x22, 0x9a);
DEFINE_GUID(GUID_HidInterface, 0x4d1e55b2, 0xf16f, 0x11cf, 0x88, 0xcb, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30);

/* hid.dll is loaded at run time, so no HID import library or DDK headers are needed. */
typedef struct { ULONG Size; USHORT VendorID, ProductID, VersionNumber; } HidAttributes;
typedef struct {
    USHORT Usage, UsagePage, InputReportByteLength, OutputReportByteLength, FeatureReportByteLength;
    USHORT Reserved[17];
    USHORT counts[10];
} HidCaps;
static BOOLEAN (WINAPI *HidD_GetAttributes_)(HANDLE, HidAttributes *);
static BOOLEAN (WINAPI *HidD_GetPreparsedData_)(HANDLE, void **);
static BOOLEAN (WINAPI *HidD_FreePreparsedData_)(void *);
static LONG (WINAPI *HidP_GetCaps_)(void *, HidCaps *);
static BOOLEAN (WINAPI *HidD_SetOutputReport_)(HANDLE, void *, ULONG);

static IMMDeviceEnumerator *enumerator;
static HANDLE mic_led = INVALID_HANDLE_VALUE, speaker_led = INVALID_HANDLE_VALUE;
static int sent_mic = -2, sent_speaker = -2;
static DWORD last_sent, last_search;
static NOTIFYICONDATAW tray;

static bool load_hid(void)
{
    HMODULE hid = LoadLibraryW(L"hid.dll");
    if (!hid)
        return false;
    HidD_GetAttributes_ = (void *)GetProcAddress(hid, "HidD_GetAttributes");
    HidD_GetPreparsedData_ = (void *)GetProcAddress(hid, "HidD_GetPreparsedData");
    HidD_FreePreparsedData_ = (void *)GetProcAddress(hid, "HidD_FreePreparsedData");
    HidP_GetCaps_ = (void *)GetProcAddress(hid, "HidP_GetCaps");
    HidD_SetOutputReport_ = (void *)GetProcAddress(hid, "HidD_SetOutputReport");
    return HidD_GetAttributes_ && HidD_GetPreparsedData_ && HidD_FreePreparsedData_ &&
           HidP_GetCaps_ && HidD_SetOutputReport_;
}

/* 1 muted, 0 not muted, -1 no default device. */
static int endpoint_muted(EDataFlow flow)
{
    IMMDevice *device = NULL;
    IAudioEndpointVolume *volume = NULL;
    BOOL muted = FALSE;
    int result = -1;
    if (SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, flow, eConsole, &device)) &&
        SUCCEEDED(IMMDevice_Activate(device, &IID_EndpointVolume, CLSCTX_ALL, NULL, (void **)&volume)) &&
        SUCCEEDED(IAudioEndpointVolume_GetMute(volume, &muted)))
        result = muted ? 1 : 0;
    if (volume) IAudioEndpointVolume_Release(volume);
    if (device) IMMDevice_Release(device);
    return result;
}

static void close_leds(void)
{
    if (mic_led != INVALID_HANDLE_VALUE) CloseHandle(mic_led);
    if (speaker_led != INVALID_HANDLE_VALUE) CloseHandle(speaker_led);
    mic_led = speaker_led = INVALID_HANDLE_VALUE;
    sent_mic = sent_speaker = -2;
}

/* Find the TouchDeck's two HID collections that carry a Mute LED. */
static void find_touchdeck(void)
{
    HDEVINFO set = SetupDiGetClassDevsW(&GUID_HidInterface, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE)
        return;
    SP_DEVICE_INTERFACE_DATA iface = {.cbSize = sizeof(iface)};
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, NULL, &GUID_HidInterface, i, &iface); ++i) {
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &iface, NULL, 0, &size, NULL);
        SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail = malloc(size);
        if (!detail)
            continue;
        detail->cbSize = sizeof(*detail);
        if (SetupDiGetDeviceInterfaceDetailW(set, &iface, detail, size, NULL, NULL)) {
            HANDLE handle = CreateFileW(detail->DevicePath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        NULL, OPEN_EXISTING, 0, NULL);
            HidAttributes attributes = {.Size = sizeof(attributes)};
            void *preparsed = NULL;
            HidCaps caps;
            bool keep = false;
            if (handle != INVALID_HANDLE_VALUE && HidD_GetAttributes_(handle, &attributes) &&
                attributes.VendorID == TOUCHDECK_VID && attributes.ProductID == TOUCHDECK_PID &&
                HidD_GetPreparsedData_(handle, &preparsed)) {
                if (HidP_GetCaps_(preparsed, &caps) >= 0 && caps.OutputReportByteLength >= 2) {
                    if (caps.UsagePage == 0x0b && mic_led == INVALID_HANDLE_VALUE)
                        mic_led = handle, keep = true;
                    else if (caps.UsagePage == 0x0c && speaker_led == INVALID_HANDLE_VALUE)
                        speaker_led = handle, keep = true;
                }
                HidD_FreePreparsedData_(preparsed);
            }
            if (!keep && handle != INVALID_HANDLE_VALUE)
                CloseHandle(handle);
        }
        free(detail);
    }
    SetupDiDestroyDeviceInfoList(set);
}

static bool send_led(HANDLE handle, BYTE report, int state)
{
    BYTE buffer[2] = {report, state == 1};
    return handle != INVALID_HANDLE_VALUE && HidD_SetOutputReport_(handle, buffer, sizeof(buffer));
}

static void update_tray(void)
{
    bool connected = mic_led != INVALID_HANDLE_VALUE || speaker_led != INVALID_HANDLE_VALUE;
    swprintf(tray.szTip, sizeof(tray.szTip) / sizeof(WCHAR), L"TouchDeck mute sync: %ls",
             connected ? L"connected" : L"TouchDeck not found");
    Shell_NotifyIconW(NIM_MODIFY, &tray);
}

static void tick(void)
{
    DWORD now = GetTickCount();
    bool connected = mic_led != INVALID_HANDLE_VALUE || speaker_led != INVALID_HANDLE_VALUE;
    if (!connected && now - last_search >= 3000) {
        last_search = now;
        find_touchdeck();
        update_tray();
    }
    if (mic_led == INVALID_HANDLE_VALUE && speaker_led == INVALID_HANDLE_VALUE)
        return;
    int speaker = endpoint_muted(eRender), mic = endpoint_muted(eCapture);
    /* Send on change, and every 5 s in case the deck restarted. */
    if (speaker == sent_speaker && mic == sent_mic && now - last_sent < 5000)
        return;
    bool ok = true;
    if (speaker_led != INVALID_HANDLE_VALUE) ok &= send_led(speaker_led, SPEAKER_REPORT, speaker);
    if (mic_led != INVALID_HANDLE_VALUE) ok &= send_led(mic_led, MIC_REPORT, mic);
    if (!ok) {             /* unplugged or restarted: look for it again */
        close_leds();
        update_tray();
        return;
    }
    sent_speaker = speaker;
    sent_mic = mic;
    last_sent = now;
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_TIMER:
        tick();
        return 0;
    case WM_TRAY:
        if (LOWORD(lparam) == WM_RBUTTONUP || LOWORD(lparam) == WM_LBUTTONUP) {
            POINT point;
            GetCursorPos(&point);
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, tray.szTip);
            AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(menu, MF_STRING, ID_QUIT, L"Quit");
            SetForegroundWindow(window);
            if (TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, window, NULL) == ID_QUIT)
                DestroyWindow(window);
            DestroyMenu(menu);
        }
        return 0;
    case WM_DESTROY:
        /* Leave the deck showing "not muted" rather than a stale "muted". */
        send_led(speaker_led, SPEAKER_REPORT, 0);
        send_led(mic_led, MIC_REPORT, 0);
        close_leds();
        Shell_NotifyIconW(NIM_DELETE, &tray);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show)
{
    (void)previous; (void)command; (void)show;
    CreateMutexW(NULL, TRUE, L"Local\\TouchDeckMuteSync");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
        return 0;   /* already running */
    if (!load_hid() || FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)) ||
        FAILED(CoCreateInstance(&CLSID_Enumerator, NULL, CLSCTX_ALL, &IID_Enumerator, (void **)&enumerator))) {
        MessageBoxW(NULL, L"Windows audio or HID services are unavailable.", L"TouchDeck mute sync", MB_ICONERROR);
        return 1;
    }
    WNDCLASSW type = {.lpfnWndProc = window_proc, .hInstance = instance, .lpszClassName = L"TouchDeckMuteSync"};
    RegisterClassW(&type);
    HWND window = CreateWindowW(type.lpszClassName, L"TouchDeck mute sync", 0, 0, 0, 0, 0, NULL, NULL, instance, NULL);
    tray = (NOTIFYICONDATAW){.cbSize = sizeof(tray), .hWnd = window, .uID = 1,
                             .uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE, .uCallbackMessage = WM_TRAY,
                             .hIcon = LoadIconW(NULL, IDI_APPLICATION)};
    wcscpy(tray.szTip, L"TouchDeck mute sync");
    Shell_NotifyIconW(NIM_ADD, &tray);
    last_search = GetTickCount() - 3000;
    SetTimer(window, 1, 500, NULL);
    MSG message;
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    IMMDeviceEnumerator_Release(enumerator);
    CoUninitialize();
    return 0;
}
