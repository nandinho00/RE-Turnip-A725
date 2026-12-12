#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <vulkan/vulkan.h>

static int has_ext(const VkExtensionProperties *exts, uint32_t count, const char *name)
{
    for (uint32_t i = 0; i < count; i++)
        if (strcmp(exts[i].extensionName, name) == 0)
            return 1;
    return 0;
}

static int report(FILE *out)
{
    HMODULE vulkan = LoadLibraryW(L"vulkan-1.dll");
    if (!vulkan)
        return 1;
    PFN_vkGetInstanceProcAddr gipa = (PFN_vkGetInstanceProcAddr)
        GetProcAddress(vulkan, "vkGetInstanceProcAddr");
    if (!gipa)
        return 2;
    PFN_vkCreateInstance create = (PFN_vkCreateInstance)gipa(NULL, "vkCreateInstance");
    PFN_vkEnumerateInstanceVersion version = (PFN_vkEnumerateInstanceVersion)
        gipa(NULL, "vkEnumerateInstanceVersion");
    uint32_t api = VK_API_VERSION_1_0;
    if (!create || !version || version(&api) != VK_SUCCESS || api < VK_API_VERSION_1_1)
        return 3;
    VkApplicationInfo app = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                              .pApplicationName = "RE-A725 Vulkan capabilities",
                              .apiVersion = api < VK_API_VERSION_1_4 ? api : VK_API_VERSION_1_4 };
    VkInstanceCreateInfo info = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                                  .pApplicationInfo = &app };
    VkInstance instance = NULL;
    VkResult result = create(&info, NULL, &instance);
    fprintf(out, "instance_result=%d\nloader_api=%u\n", result, api);
    if (result != VK_SUCCESS)
        return 4;
#define GET(type, name) PFN_vk##type name = (PFN_vk##type)gipa(instance, "vk" #type)
    GET(EnumeratePhysicalDevices, enumerate);
    GET(EnumerateDeviceExtensionProperties, extensions);
    GET(GetPhysicalDeviceProperties, properties);
    GET(GetPhysicalDeviceProperties2, properties2);
    GET(GetPhysicalDeviceFeatures2, features2);
    GET(DestroyInstance, destroy);
#undef GET
    if (!enumerate || !extensions || !properties || !properties2 || !features2 || !destroy)
        return 5;
    uint32_t devices = 0;
    if (enumerate(instance, &devices, NULL) != VK_SUCCESS || !devices)
        return 6;
    VkPhysicalDevice *list = calloc(devices, sizeof(*list));
    if (!list || enumerate(instance, &devices, list) != VK_SUCCESS)
        return 7;
    for (uint32_t d = 0; d < devices; d++) {
        VkPhysicalDevice device = list[d];
        VkPhysicalDeviceProperties base;
        properties(device, &base);
        uint32_t api = base.apiVersion < app.apiVersion ? base.apiVersion : app.apiVersion;
        uint32_t count = 0;
        fprintf(out, "\n[Device %u]\nname=%s\napi=%u.%u.%u\nvendor=%#x\ndevice=%#x\n",
                d, base.deviceName, VK_API_VERSION_MAJOR(base.apiVersion), VK_API_VERSION_MINOR(base.apiVersion),
                VK_API_VERSION_PATCH(base.apiVersion), base.vendorID, base.deviceID);
        result = extensions(device, NULL, &count, NULL);
        if (result != VK_SUCCESS)
            return 8;
        VkExtensionProperties *exts = calloc(count ? count : 1, sizeof(*exts));
        if (!exts || extensions(device, NULL, &count, exts) != VK_SUCCESS)
            return 9;
        fprintf(out, "extensions=%u\n", count);
        for (uint32_t i = 0; i < count; i++)
            fprintf(out, "%s=%u\n", exts[i].extensionName, exts[i].specVersion);
#include "queries.inc"
        free(exts);
    }
    free(list);
    destroy(instance, NULL);
    FreeLibrary(vulkan);
    return 0;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show)
{
    (void)instance;
    (void)previous;
    (void)command;
    (void)show;
    wchar_t path[4096];
    DWORD size = GetModuleFileNameW(NULL, path, 4096);
    if (!size || size >= 4096)
        return 1;
    wchar_t *filename = wcsrchr(path, L'\\');
    if (!filename || filename - path > 4050)
        return 2;
    wcscpy(filename + 1, L"re9-vulkan-caps.txt");
    FILE *out = _wfopen(path, L"wb");
    if (!out) {
        MessageBoxW(NULL, L"Nao foi possivel gravar re9-vulkan-caps.txt.",
                    L"RE-A725 Vulkan", MB_OK | MB_ICONERROR);
        return 3;
    }
    int result = report(out);
    fprintf(out, "\nreport_status=%d\n", result);
    fclose(out);
    return result;
}
