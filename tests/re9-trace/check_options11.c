#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>
#include <wchar.h>

typedef HRESULT (WINAPI *create_device_proc)(IUnknown *, D3D_FEATURE_LEVEL, REFIID, void **);

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR args, int show)
{
    (void)instance;
    (void)previous;
    (void)args;
    (void)show;

    wchar_t path[32768];
    const wchar_t filename[] = L"re9-options11.txt";
    const DWORD capacity = sizeof(path) / sizeof(path[0]);
    DWORD length = GetModuleFileNameW(NULL, path, capacity);
    wchar_t *separator = length && length < capacity ? wcsrchr(path, L'\\') : NULL;
    if (!separator || (size_t)(separator + 1 - path) + sizeof(filename) / sizeof(filename[0]) > capacity)
        return 1;

    memcpy(separator + 1, filename, sizeof(filename));
    FILE *log = _wfopen(path, L"w");
    if (!log)
    {
        MessageBoxW(NULL, L"Cannot write re9-options11.txt.", L"RE9 Options11", MB_ICONERROR);
        return 1;
    }

    HMODULE dll = LoadLibraryW(L"d3d12.dll");
    create_device_proc create_device = dll ? (create_device_proc)GetProcAddress(dll, "D3D12CreateDevice") : NULL;
    ID3D12Device *device = NULL;
    if (dll && GetModuleFileNameW(dll, path, capacity) < capacity)
        fprintf(log, "D3D12 module: %ls\n", path);
    HRESULT hr = create_device ? create_device(NULL, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&device) : E_FAIL;
    fprintf(log, "D3D12CreateDevice=%08lx\n", (unsigned long)hr);
    D3D12_FEATURE_DATA_D3D12_OPTIONS11 options11 = {0};

    if (SUCCEEDED(hr))
    {
        hr = ID3D12Device_CheckFeatureSupport(device, D3D12_FEATURE_D3D12_OPTIONS11, &options11, sizeof(options11));
        fprintf(log, "CheckFeatureSupport(OPTIONS11)=%08lx\n", (unsigned long)hr);
        if (SUCCEEDED(hr))
            fprintf(log, "AtomicInt64OnDescriptorHeapResourceSupported=%d\n",
                    options11.AtomicInt64OnDescriptorHeapResourceSupported);
        ID3D12Device_Release(device);
    }
    if (dll)
        FreeLibrary(dll);
    fclose(log);

    BOOL available = SUCCEEDED(hr) && options11.AtomicInt64OnDescriptorHeapResourceSupported;
    MessageBoxW(NULL, available ? L"OPTIONS11 reports Atomic64 available. See re9-options11.txt."
        : L"OPTIONS11 Atomic64 is unavailable or could not be queried. See re9-options11.txt.",
        L"RE9 Options11", available ? MB_ICONINFORMATION : MB_ICONWARNING);
    return available ? 0 : 1;
}
