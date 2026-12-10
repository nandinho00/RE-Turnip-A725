#include <vulkan/vk_layer.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <sys/uio.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

#define EXPORT extern "C" __attribute__((visibility("default")))
static constexpr char layer_name[] = "VK_LAYER_RE9_visibility";
static constexpr size_t limit = 16384;
static std::atomic<unsigned> lines{0};
static std::mutex mutex;

static void log(const char *fmt, ...)
{
    unsigned seq = lines.fetch_add(1, std::memory_order_relaxed);
    if (seq > 2048) return;
    char body[740], line[800];
    va_list args;
    va_start(args, fmt);
    vsnprintf(body, sizeof(body), fmt, args);
    va_end(args);
    snprintf(line, sizeof(line), "seq=%u %s", seq, seq == 2048 ? "output limit reached" : body);
#ifdef __ANDROID__
    __android_log_write(ANDROID_LOG_INFO, "RE9VIS", line);
#else
    fprintf(stderr, "RE9VIS %s\n", line);
#endif
}

template<class H> static uint64_t key(H h) { return (uint64_t)(uintptr_t)h; }
template<class H> static void *dispatch(H h) { return h ? *reinterpret_cast<void **>(h) : nullptr; }
template<class M, class K, class V> static void save(M &map, K k, V v)
{
    auto i = map.find(k);
    if (i != map.end()) i->second = v;
    else if (map.size() < limit) map.emplace(k, v);
}
struct Instance { PFN_vkGetInstanceProcAddr gipa; PFN_GetPhysicalDeviceProcAddr phys; VkInstance handle; };
struct Device { PFN_vkGetDeviceProcAddr gdpa; VkDevice handle; };
static std::unordered_map<void *, Instance> instances;
static std::unordered_map<void *, Device> devices;
static std::unordered_map<void *, Instance> physicals;

template<class F, class H> static F device_proc(H h, const char *name)
{
    Device d{};
    {
        std::lock_guard<std::mutex> guard(mutex);
        auto i = devices.find(dispatch(h));
        if (i != devices.end()) d = i->second;
    }
    return d.gdpa ? reinterpret_cast<F>(d.gdpa(d.handle, name)) : nullptr;
}

struct Target { uint64_t hash; const char *dxil; unsigned word, bias; };
#include "targets.h"
static uint64_t hash(const void *bytes, size_t size)
{
    uint64_t h = 0xcbf29ce484222325ull;
    auto p = static_cast<const uint8_t *>(bytes);
    for (size_t i = 0; i < size; i++) h = (h * 0x100000001b3ull) ^ p[i];
    return h;
}
static const Target *target(const VkShaderModuleCreateInfo *info)
{
    if (!info || !info->pCode) return nullptr;
    auto h = hash(info->pCode, info->codeSize);
    for (const auto &t : targets) if (h == t.hash) return &t;
    return nullptr;
}
struct Buffer { uint64_t size, address, memory, offset; };
struct Map { const void *ptr; uint64_t offset, size; };
struct View { uint64_t buffer, offset, size, address; };
struct Bytes { std::array<uint8_t, 64> data; size_t size; View view; bool ambiguous; };
struct Command {
    uint64_t graphics{}, compute{}, graphics_set{}, compute_set{};
    uint64_t descriptor_addresses[8]{}, graphics_db{}, compute_db{};
    uint32_t graphics_words[3]{}, compute_words[3]{};
    uint32_t graphics_mask{}, compute_mask{};
    bool matched{};
};
struct ViewKey {
    uint64_t set; uint32_t element;
    bool operator==(const ViewKey &other) const { return set == other.set && element == other.element; }
};
struct ViewHash { size_t operator()(const ViewKey &k) const { return k.set ^ (uint64_t(k.element) << 32); } };
struct Event { unsigned serial; const char *op; uint64_t cmd, a, b, x, y, size; };
static std::unordered_map<uint64_t, const Target *> shaders, pipelines;
static std::unordered_map<uint64_t, Buffer> buffers;
static std::unordered_map<uint64_t, Map> maps;
static std::unordered_map<uint64_t, uint64_t> memory_sizes;
static std::unordered_map<ViewKey, View, ViewHash> views;
static std::unordered_map<uint64_t, Bytes> descriptors;
static std::unordered_map<uint64_t, Command> commands;
static std::array<Event, 2048> history{};
static std::array<uint64_t, 32> watched{};
static unsigned history_serial;

static void emit(const Event &e)
{
    log("event=%s record=%u cmd=%" PRIx64 " a=%" PRIx64 " b=%" PRIx64
        " x=%" PRIx64 " y=%" PRIx64 " size=%" PRIu64,
        e.op, e.serial, e.cmd, e.a, e.b, e.x, e.y, e.size);
}
static void event(const char *op, uint64_t cmd, uint64_t a, uint64_t b, uint64_t x, uint64_t y, uint64_t size)
{
    Event e{++history_serial, op, cmd, a, b, x, y, size};
    history[e.serial % history.size()] = e;
    for (auto w : watched)
        if (w && (w == a || w == b)) { emit(e); break; }
}
static void watch(uint64_t buffer)
{
    if (!buffer) return;
    for (auto &w : watched) {
        if (w == buffer) return;
        if (!w) {
            w = buffer;
            unsigned first = history_serial >= history.size() ? history_serial - history.size() + 1 : 1;
            for (unsigned n = first; n <= history_serial; ++n) {
                auto &e = history[n % history.size()];
                if (e.serial == n && (e.a == buffer || e.b == buffer)) emit(e);
            }
            return;
        }
    }
}
static uint64_t buffer_at(uint64_t address)
{
    uint64_t match = 0;
    for (auto &[id, b] : buffers)
        if (b.address && address >= b.address && address - b.address < b.size) {
            if (match) return 0; // Aliases are ambiguous.
            match = id;
        }
    return match;
}
static void show_view(View v, const char *source, uint64_t stride = 0)
{
    uint64_t b = v.buffer ? v.buffer : buffer_at(v.address);
    auto i = buffers.find(b);
    if (i != buffers.end() && !v.buffer) v.offset = v.address - i->second.address;
    if (v.buffer && i != buffers.end() && i->second.address && v.offset <= UINT64_MAX - i->second.address)
        v.address = i->second.address + v.offset;
    log("view via=%s stride=%" PRIu64 " buffer=%" PRIx64 " offset=%" PRIu64
        " range=%" PRIu64 " address=%" PRIx64 " memory=%" PRIx64 " memory_offset=%" PRIu64,
        source, stride, b, v.offset, v.size, v.address, i == buffers.end() ? 0 : i->second.memory,
        i == buffers.end() ? 0 : i->second.offset);
    watch(b);
}
static bool sample(uint64_t buffer, uint64_t address, void *out, size_t size)
{
    auto b = buffers.find(buffer);
    if (b == buffers.end()) return false;
    if (address < b->second.address || address - b->second.address >= b->second.size) return false;
    auto m = maps.find(b->second.memory);
    auto offset = address - b->second.address;
    if (m == maps.end() || size > b->second.size - offset ||
        offset > UINT64_MAX - b->second.offset) return false;
    offset += b->second.offset;
    if (offset < m->second.offset) return false;
    offset -= m->second.offset;
    if (offset > m->second.size || size > m->second.size - offset) return false;
    iovec dst{out, size}, src{const_cast<uint8_t *>(static_cast<const uint8_t *>(m->second.ptr)) + offset, size};
    return process_vm_readv(getpid(), &dst, 1, &src, 1, 0) == static_cast<ssize_t>(size);
}

static void work(VkCommandBuffer cb, bool compute, const char *op)
{
    std::lock_guard<std::mutex> guard(mutex);
    if (lines.load(std::memory_order_relaxed) > 2048) return;
    auto s = commands.find(key(cb));
    if (s == commands.end()) return;
    auto &c = s->second;
    auto p = pipelines.find(compute ? c.compute : c.graphics);
    if (p == pipelines.end()) return;
    auto &t = *p->second;
    c.matched = true;
    uint32_t mask = compute ? c.compute_mask : c.graphics_mask;
    if (!(mask & (1u << t.word))) {
        log("shader=%s cmd=%" PRIx64 " op=%s unresolved=push-constant", t.dxil, key(cb), op);
        return;
    }
    uint64_t slot = uint64_t((compute ? c.compute_words : c.graphics_words)[t.word]) + t.bias;
    uint64_t set = compute ? c.compute_set : c.graphics_set;
    uint64_t db = compute ? c.compute_db : c.graphics_db;
    log("shader=%s cmd=%" PRIx64 " op=%s set2=%" PRIx64 " db_set2=%" PRIx64 " slot=%" PRIu64,
        t.dxil, key(cb), op, set, db, slot);
    auto v = slot <= UINT32_MAX ? views.find({set, uint32_t(slot)}) : views.end();
    if (v != views.end()) show_view(v->second, "descriptor-set");
    else if (db) {
        // Binding 0 and stride are hypotheses. Report only byte-identical matches, never synthesize a view.
        unsigned matches = 0;
        auto descriptor_buffer = buffer_at(db);
        for (uint64_t stride : {16, 24, 32, 48, 64, 96, 128}) {
            if (slot > (UINT64_MAX - db) / stride) continue;
            for (size_t size : {16, 24, 32, 48, 64}) {
                if (size > stride) continue;
                std::array<uint8_t,64> bytes{};
                if (!sample(descriptor_buffer, db + stride * slot, bytes.data(), size)) continue;
                auto match = descriptors.find(hash(bytes.data(), size));
                if (match != descriptors.end() && !match->second.ambiguous &&
                    size == match->second.size && !memcmp(bytes.data(), match->second.data.data(), size)) {
                    show_view(match->second.view, "descriptor-bytes-candidate", stride);
                    ++matches;
                }
            }
        }
        if (!matches) log("unresolved=descriptor-buffer-no-byte-match");
    } else log("unresolved=no-descriptor");
}

#define VKFN(ret, name, ...) static VKAPI_ATTR ret VKAPI_CALL layer_##name(__VA_ARGS__)
#define NEXT(name, h) auto next = device_proc<PFN_vk##name>(h, "vk" #name)
#define LOCK std::lock_guard<std::mutex> guard(mutex)

static Instance instance_for(void *id)
{
    LOCK;
    auto i = instances.find(id);
    if (i != instances.end()) return i->second;
    auto p = physicals.find(id);
    return p == physicals.end() ? Instance{} : p->second;
}
VKFN(VkResult, CreateInstance, const VkInstanceCreateInfo *info, const VkAllocationCallbacks *alloc, VkInstance *out)
{
    auto link = (VkLayerInstanceCreateInfo *)info->pNext;
    while (link && (link->sType != VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO ||
                     link->function != VK_LAYER_LINK_INFO)) link = (VkLayerInstanceCreateInfo *)link->pNext;
    if (!link || !link->u.pLayerInfo) return VK_ERROR_INITIALIZATION_FAILED;
    auto gipa = link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    auto phys = link->u.pLayerInfo->pfnNextGetPhysicalDeviceProcAddr;
    auto create = reinterpret_cast<PFN_vkCreateInstance>(gipa(nullptr, "vkCreateInstance"));
    if (!create) return VK_ERROR_INITIALIZATION_FAILED;
    link->u.pLayerInfo = link->u.pLayerInfo->pNext;
    VkResult r = create(info, alloc, out);
    if (r == VK_SUCCESS) {
        LOCK;
        instances.emplace(dispatch(*out), Instance{gipa, phys, *out});
        log("instance active pid=%d", getpid());
    }
    return r;
}
VKFN(void, DestroyInstance, VkInstance inst, const VkAllocationCallbacks *alloc)
{
    auto i = instance_for(dispatch(inst));
    auto next = reinterpret_cast<PFN_vkDestroyInstance>(i.gipa(inst, "vkDestroyInstance"));
    {
        LOCK;
        instances.erase(dispatch(inst));
        for (auto p = physicals.begin(); p != physicals.end(); )
            if (p->second.handle == inst) p = physicals.erase(p);
            else ++p;
    }
    next(inst, alloc);
}
VKFN(VkResult, EnumeratePhysicalDevices, VkInstance inst, uint32_t *count, VkPhysicalDevice *out)
{
    auto i = instance_for(dispatch(inst));
    auto next = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(i.gipa(inst,"vkEnumeratePhysicalDevices"));
    auto r = next(inst, count, out);
    if (out && (r == VK_SUCCESS || r == VK_INCOMPLETE)) {
        LOCK;
        for (uint32_t n = 0; n < *count; ++n) physicals[dispatch(out[n])] = i;
    }
    return r;
}
VKFN(VkResult, CreateDevice, VkPhysicalDevice phys, const VkDeviceCreateInfo *info,
    const VkAllocationCallbacks *alloc, VkDevice *out)
{
    auto link = (VkLayerDeviceCreateInfo *)info->pNext;
    while (link && (link->sType != VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO ||
                    link->function != VK_LAYER_LINK_INFO)) link = (VkLayerDeviceCreateInfo *)link->pNext;
    if (!link || !link->u.pLayerInfo) return VK_ERROR_INITIALIZATION_FAILED;
    auto i = instance_for(dispatch(phys));
    auto gipa = link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    auto gdpa = link->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    auto create = reinterpret_cast<PFN_vkCreateDevice>(gipa(i.handle,"vkCreateDevice"));
    if (!create) return VK_ERROR_INITIALIZATION_FAILED;
    link->u.pLayerInfo = link->u.pLayerInfo->pNext;
    auto r = create(phys, info, alloc, out);
    if (r == VK_SUCCESS) {
        VkPhysicalDeviceProperties props{};
        auto properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
            gipa(i.handle,"vkGetPhysicalDeviceProperties"));
        if (properties) properties(phys,&props);
        LOCK;
        devices.emplace(dispatch(*out), Device{gdpa,*out});
        log("device active pid=%d gpu=%s vendor=%04x device=%08x driver_version=%08x vulkan=%u.%u.%u",
            getpid(),props.deviceName,props.vendorID,props.deviceID,props.driverVersion,
            VK_API_VERSION_MAJOR(props.apiVersion),VK_API_VERSION_MINOR(props.apiVersion),
            VK_API_VERSION_PATCH(props.apiVersion));
    }
    return r;
}
VKFN(void, DestroyDevice, VkDevice dev, const VkAllocationCallbacks *a)
{
    NEXT(DestroyDevice,dev);
    { LOCK; devices.erase(dispatch(dev)); }
    next(dev,a);
}
VKFN(VkResult, CreateShaderModule, VkDevice d,const VkShaderModuleCreateInfo *i,const VkAllocationCallbacks *a,VkShaderModule *o)
{
    NEXT(CreateShaderModule,d);
    auto r=next(d,i,a,o);
    if (r==VK_SUCCESS) if (auto t=target(i)) { LOCK; save(shaders,key(*o),t); log("module dxil=%s spv=%" PRIx64,t->dxil,t->hash); }
    return r;
}
VKFN(void, DestroyShaderModule, VkDevice d,VkShaderModule m,const VkAllocationCallbacks *a)
{
    NEXT(DestroyShaderModule,d);
    { LOCK; shaders.erase(key(m)); }
    next(d,m,a);
}
static const Target *stage(const VkPipelineShaderStageCreateInfo &s)
{
    auto previous=shaders.find(key(s.module));
    if (previous!=shaders.end()) return previous->second;
    for (auto p=(const VkBaseInStructure *)s.pNext; p; p=p->pNext)
        if (p->sType==VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO)
            return target(reinterpret_cast<const VkShaderModuleCreateInfo *>(p));
    return nullptr;
}
VKFN(VkResult, CreateComputePipelines, VkDevice d,VkPipelineCache cache,uint32_t n,const VkComputePipelineCreateInfo *i,const VkAllocationCallbacks *a,VkPipeline *o)
{
    NEXT(CreateComputePipelines,d);
    auto r=next(d,cache,n,i,a,o);
    if (r==VK_SUCCESS) { LOCK; for (uint32_t j=0;j<n;j++) if (o[j]) if (auto t=stage(i[j].stage)) save(pipelines,key(o[j]),t); }
    return r;
}
VKFN(VkResult, CreateGraphicsPipelines, VkDevice d,VkPipelineCache cache,uint32_t n,const VkGraphicsPipelineCreateInfo *i,const VkAllocationCallbacks *a,VkPipeline *o)
{
    NEXT(CreateGraphicsPipelines,d);
    auto r=next(d,cache,n,i,a,o);
    if (r==VK_SUCCESS) {
        LOCK;
        for (uint32_t j=0;j<n;j++) if (o[j]) {
            const Target *t=nullptr;
            for (uint32_t k=0;k<i[j].stageCount && !t;k++) t=stage(i[j].pStages[k]);
            for (auto p=(const VkBaseInStructure *)i[j].pNext;p&&!t;p=p->pNext)
                if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR) {
                    const auto *libs=reinterpret_cast<const VkPipelineLibraryCreateInfoKHR *>(p);
                    for (uint32_t k=0;k<libs->libraryCount && !t;k++) {
                        auto lib=pipelines.find(key(libs->pLibraries[k]));
                        if(lib!=pipelines.end()) t=lib->second;
                    }
                }
            if (t) save(pipelines,key(o[j]),t);
        }
    }
    return r;
}
VKFN(void, DestroyPipeline, VkDevice d,VkPipeline p,const VkAllocationCallbacks *a)
{
    NEXT(DestroyPipeline,d);
    { LOCK; pipelines.erase(key(p)); }
    next(d,p,a);
}
VKFN(VkResult, CreateBuffer, VkDevice d,const VkBufferCreateInfo *i,const VkAllocationCallbacks *a,VkBuffer *o)
{
    NEXT(CreateBuffer,d);
    auto r=next(d,i,a,o);
    if (r==VK_SUCCESS) { LOCK; save(buffers,key(*o),Buffer{i->size,0,0,0}); event("create-buffer",0,key(*o),0,i->usage,0,i->size); }
    return r;
}
VKFN(void, DestroyBuffer, VkDevice d,VkBuffer b,const VkAllocationCallbacks *a)
{
    NEXT(DestroyBuffer,d);
    { LOCK; event("destroy-buffer",0,key(b),0,0,0,0); buffers.erase(key(b)); for(auto &w:watched) if(w==key(b))w=0; }
    next(d,b,a);
}
static void bound(VkBuffer buffer,VkDeviceMemory mem,VkDeviceSize off)
{
    auto b=buffers.find(key(buffer));
    if(b!=buffers.end()){ b->second.memory=key(mem); b->second.offset=off; }
    event("bind-memory",0,key(buffer),0,key(mem),off,0);
}
VKFN(VkResult, BindBufferMemory, VkDevice d,VkBuffer b,VkDeviceMemory m,VkDeviceSize o)
{
    NEXT(BindBufferMemory,d);
    auto r=next(d,b,m,o);
    if(r==VK_SUCCESS){LOCK; bound(b,m,o);}
    return r;
}
#define BIND2(name) VKFN(VkResult,name,VkDevice d,uint32_t n,const VkBindBufferMemoryInfo *i) { \
    NEXT(name,d); auto r=next(d,n,i); if(r==VK_SUCCESS){ LOCK; for(uint32_t j=0;j<n;j++) bound(i[j].buffer,i[j].memory,i[j].memoryOffset); } return r; }
BIND2(BindBufferMemory2)
BIND2(BindBufferMemory2KHR)
#define BDA(name) VKFN(VkDeviceAddress,name,VkDevice d,const VkBufferDeviceAddressInfo *i) { \
    NEXT(name,d); auto r=next(d,i); { LOCK; auto b=buffers.find(key(i->buffer)); if(b!=buffers.end()) b->second.address=r; } return r; }
BDA(GetBufferDeviceAddress)
BDA(GetBufferDeviceAddressKHR)
VKFN(VkResult, AllocateMemory,VkDevice d,const VkMemoryAllocateInfo *i,const VkAllocationCallbacks *a,VkDeviceMemory *m)
{
    NEXT(AllocateMemory,d); auto r=next(d,i,a,m);
    if(r==VK_SUCCESS){LOCK;save(memory_sizes,key(*m),i->allocationSize);}
    return r;
}
VKFN(void, FreeMemory,VkDevice d,VkDeviceMemory m,const VkAllocationCallbacks *a)
{
    NEXT(FreeMemory,d); {LOCK; memory_sizes.erase(key(m)); maps.erase(key(m));} next(d,m,a);
}
static void mapped(VkDeviceMemory m, VkDeviceSize offset, VkDeviceSize size, const void *p)
{
    auto it=memory_sizes.find(key(m));
    if(size==VK_WHOLE_SIZE) {
        if(it==memory_sizes.end() || offset>it->second) return;
        size=it->second-offset;
    }
    save(maps,key(m),Map{p,offset,size});
}
VKFN(VkResult, MapMemory,VkDevice d,VkDeviceMemory m,VkDeviceSize o,VkDeviceSize s,VkMemoryMapFlags f,void **p)
{
    NEXT(MapMemory,d); auto r=next(d,m,o,s,f,p);
    if(r==VK_SUCCESS){LOCK; mapped(m,o,s,*p);}
    return r;
}
VKFN(void, UnmapMemory,VkDevice d,VkDeviceMemory m)
{
    NEXT(UnmapMemory,d); {LOCK;maps.erase(key(m));} next(d,m);
}
#define MAP2(name) VKFN(VkResult,name,VkDevice d,const VkMemoryMapInfoKHR *i,void **p) { \
    NEXT(name,d); auto r=next(d,i,p); if(r==VK_SUCCESS){LOCK;mapped(i->memory,i->offset,i->size,*p);}return r; }
MAP2(MapMemory2KHR)
#define UNMAP2(name) VKFN(VkResult,name,VkDevice d,const VkMemoryUnmapInfoKHR *i) { \
    NEXT(name,d); {LOCK;maps.erase(key(i->memory));}return next(d,i); }
UNMAP2(UnmapMemory2KHR)
VKFN(void, GetDescriptorEXT,VkDevice d,const VkDescriptorGetInfoEXT *i,size_t s,void *p)
{
    NEXT(GetDescriptorEXT,d); next(d,i,s,p);
    if(i->type!=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER || !i->data.pStorageBuffer || !s || s>64) return;
    Bytes b{}; b.size=s;
    memcpy(b.data.data(),p,s);
    b.view={0,0,i->data.pStorageBuffer->range,i->data.pStorageBuffer->address};
    LOCK;
    const auto h=hash(p,s);
    auto previous=descriptors.find(h);
    if(previous!=descriptors.end()) {
        auto &old=previous->second;
        if (old.size!=s || memcmp(old.data.data(),p,s) || old.view.address!=b.view.address ||
            old.view.size!=b.view.size) old.ambiguous=true;
    } else save(descriptors,h,b);
}
VKFN(void, UpdateDescriptorSets,VkDevice d,uint32_t n,const VkWriteDescriptorSet *w,uint32_t nc,const VkCopyDescriptorSet *c)
{
    NEXT(UpdateDescriptorSets,d); next(d,n,w,nc,c);
    LOCK;
    for(uint32_t i=0;i<n;i++) if(w[i].dstBinding==0) for(uint32_t j=0;j<w[i].descriptorCount;j++) {
        ViewKey k{key(w[i].dstSet),w[i].dstArrayElement+j};
        if(w[i].descriptorType==VK_DESCRIPTOR_TYPE_STORAGE_BUFFER && w[i].pBufferInfo) {
            auto &b=w[i].pBufferInfo[j]; save(views,k,View{key(b.buffer),b.offset,b.range,0});
        } else views.erase(k);
    }
    for(uint32_t i=0;i<nc;i++) if(c[i].dstBinding==0) for(uint32_t j=0;j<c[i].descriptorCount;j++) {
        ViewKey k{key(c[i].dstSet),c[i].dstArrayElement+j};
        auto source=views.find({key(c[i].srcSet),c[i].srcArrayElement+j});
        if(c[i].srcBinding==0 && source!=views.end()) save(views,k,source->second);
        else views.erase(k);
    }
}
VKFN(VkResult, BeginCommandBuffer,VkCommandBuffer c,const VkCommandBufferBeginInfo *i)
{
    NEXT(BeginCommandBuffer,c); auto r=next(c,i);
    if(r==VK_SUCCESS){LOCK;save(commands,key(c),Command{});}
    return r;
}
VKFN(void, FreeCommandBuffers,VkDevice d,VkCommandPool p,uint32_t n,const VkCommandBuffer *c)
{
    NEXT(FreeCommandBuffers,d); {LOCK;for(uint32_t i=0;i<n;i++) commands.erase(key(c[i]));} next(d,p,n,c);
}
VKFN(void, CmdBindPipeline,VkCommandBuffer c,VkPipelineBindPoint bp,VkPipeline p)
{
    NEXT(CmdBindPipeline,c); next(c,bp,p);
    LOCK; auto i=commands.find(key(c)); if(i==commands.end()) return;
    if(bp==VK_PIPELINE_BIND_POINT_COMPUTE) i->second.compute=key(p);
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS) i->second.graphics=key(p);
}
VKFN(void, CmdBindDescriptorSets,VkCommandBuffer c,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t first,uint32_t n,const VkDescriptorSet *sets,uint32_t dc,const uint32_t *off)
{
    NEXT(CmdBindDescriptorSets,c); next(c,bp,l,first,n,sets,dc,off);
    if(first>2 || n<=2-first) return;
    LOCK; auto i=commands.find(key(c)); if(i==commands.end()) return;
    if(bp==VK_PIPELINE_BIND_POINT_COMPUTE) {i->second.compute_set=key(sets[2-first]);i->second.compute_db=0;}
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS) {i->second.graphics_set=key(sets[2-first]);i->second.graphics_db=0;}
}
VKFN(void, CmdBindDescriptorBuffersEXT,VkCommandBuffer c,uint32_t n,const VkDescriptorBufferBindingInfoEXT *i)
{
    NEXT(CmdBindDescriptorBuffersEXT,c); next(c,n,i);
    LOCK; auto it=commands.find(key(c)); if(it==commands.end()) return;
    for(unsigned j=0;j<8;j++) it->second.descriptor_addresses[j]=j<n?i[j].address:0;
}
VKFN(void, CmdSetDescriptorBufferOffsetsEXT,VkCommandBuffer c,VkPipelineBindPoint bp,VkPipelineLayout l,uint32_t first,uint32_t n,const uint32_t *indices,const VkDeviceSize *offsets)
{
    NEXT(CmdSetDescriptorBufferOffsetsEXT,c); next(c,bp,l,first,n,indices,offsets);
    if(first>2 || n<=2-first) return;
    LOCK; auto i=commands.find(key(c)); if(i==commands.end()) return;
    auto j=indices[2-first];
    uint64_t base=j<8?i->second.descriptor_addresses[j]:0;
    uint64_t address=base && offsets[2-first]<=UINT64_MAX-base?base+offsets[2-first]:0;
    if(bp==VK_PIPELINE_BIND_POINT_COMPUTE){i->second.compute_db=address;i->second.compute_set=0;}
    if(bp==VK_PIPELINE_BIND_POINT_GRAPHICS){i->second.graphics_db=address;i->second.graphics_set=0;}
}
VKFN(void, CmdPushConstants,VkCommandBuffer c,VkPipelineLayout l,VkShaderStageFlags stages,uint32_t offset,uint32_t size,const void *data)
{
    NEXT(CmdPushConstants,c); next(c,l,stages,offset,size,data);
    LOCK; auto i=commands.find(key(c)); if(i==commands.end()) return;
    for(unsigned n=0;n<3;n++) if(n*4>=offset && n*4-offset+4<=size) {
        auto p=static_cast<const uint8_t *>(data)+n*4-offset;
        if(stages&VK_SHADER_STAGE_COMPUTE_BIT){memcpy(&i->second.compute_words[n],p,4);i->second.compute_mask|=1u<<n;}
        if(stages&VK_SHADER_STAGE_FRAGMENT_BIT){memcpy(&i->second.graphics_words[n],p,4);i->second.graphics_mask|=1u<<n;}
    }
}
VKFN(void, CmdDispatch,VkCommandBuffer c,uint32_t x,uint32_t y,uint32_t z)
{ NEXT(CmdDispatch,c); work(c,true,"dispatch"); next(c,x,y,z); }
VKFN(void, CmdDraw,VkCommandBuffer c,uint32_t n,uint32_t i,uint32_t a,uint32_t b)
{ NEXT(CmdDraw,c); work(c,false,"draw"); next(c,n,i,a,b); }
VKFN(void, CmdDrawIndexed,VkCommandBuffer c,uint32_t n,uint32_t i,uint32_t a,int32_t b,uint32_t d)
{ NEXT(CmdDrawIndexed,c); work(c,false,"draw-indexed"); next(c,n,i,a,b,d); }
VKFN(void, CmdDispatchIndirect,VkCommandBuffer c,VkBuffer b,VkDeviceSize o)
{ NEXT(CmdDispatchIndirect,c); work(c,true,"dispatch-indirect"); next(c,b,o); }
#define DRAW_INDIRECT(name) VKFN(void,name,VkCommandBuffer c,VkBuffer b,VkDeviceSize o,uint32_t n,uint32_t s) { \
    NEXT(name,c); work(c,false,#name); next(c,b,o,n,s); }
DRAW_INDIRECT(CmdDrawIndirect)
DRAW_INDIRECT(CmdDrawIndexedIndirect)
#define DRAW_COUNT(name) VKFN(void,name,VkCommandBuffer c,VkBuffer b,VkDeviceSize o,VkBuffer count,VkDeviceSize co,uint32_t n,uint32_t s) { \
    NEXT(name,c); work(c,false,#name); next(c,b,o,count,co,n,s); }
DRAW_COUNT(CmdDrawIndirectCount)
DRAW_COUNT(CmdDrawIndirectCountKHR)
DRAW_COUNT(CmdDrawIndexedIndirectCount)
DRAW_COUNT(CmdDrawIndexedIndirectCountKHR)
VKFN(void, CmdFillBuffer,VkCommandBuffer c,VkBuffer b,VkDeviceSize o,VkDeviceSize s,uint32_t value)
{ NEXT(CmdFillBuffer,c); {LOCK; event("fill",key(c),key(b),0,o,value,s);} next(c,b,o,s,value); }
VKFN(void, CmdCopyBuffer,VkCommandBuffer c,VkBuffer a,VkBuffer b,uint32_t n,const VkBufferCopy *r)
{ NEXT(CmdCopyBuffer,c); {LOCK; for(uint32_t j=0;j<n;j++) event("copy",key(c),key(a),key(b),r[j].srcOffset,r[j].dstOffset,r[j].size);} next(c,a,b,n,r); }
#define COPY2(name) VKFN(void,name,VkCommandBuffer c,const VkCopyBufferInfo2 *i) { \
 NEXT(name,c); {LOCK; for(uint32_t j=0;j<i->regionCount;j++) { auto &r=i->pRegions[j]; event("copy",key(c),key(i->srcBuffer),key(i->dstBuffer),r.srcOffset,r.dstOffset,r.size); }}next(c,i); }
COPY2(CmdCopyBuffer2)
COPY2(CmdCopyBuffer2KHR)
static void barriers(VkCommandBuffer c,const VkDependencyInfo *i)
{
    LOCK;
    for(uint32_t j=0;j<i->bufferMemoryBarrierCount;j++) {
        const auto &b=i->pBufferMemoryBarriers[j];
        event("buffer-barrier2",key(c),key(b.buffer),0,b.srcAccessMask,b.dstAccessMask,b.size);
        event("barrier2-stages-offset",key(c),key(b.buffer),0,b.srcStageMask,b.dstStageMask,b.offset);
    }
    auto cmd=commands.find(key(c));
    if(cmd!=commands.end() && cmd->second.matched)
        for(uint32_t j=0;j<i->memoryBarrierCount;j++) {
            const auto &b=i->pMemoryBarriers[j];
            log("global-barrier2 cmd=%" PRIx64 " stages=%" PRIx64 "/%" PRIx64 " access=%" PRIx64 "/%" PRIx64,
                key(c),b.srcStageMask,b.dstStageMask,b.srcAccessMask,b.dstAccessMask);
        }
}
#define BARRIER2(name) VKFN(void,name,VkCommandBuffer c,const VkDependencyInfo *i) { NEXT(name,c); barriers(c,i);next(c,i); }
BARRIER2(CmdPipelineBarrier2)
BARRIER2(CmdPipelineBarrier2KHR)
VKFN(void, CmdPipelineBarrier,VkCommandBuffer c,VkPipelineStageFlags a,VkPipelineStageFlags b,VkDependencyFlags f,uint32_t nm,const VkMemoryBarrier *m,uint32_t nb,const VkBufferMemoryBarrier *v,uint32_t ni,const VkImageMemoryBarrier *i)
{
    NEXT(CmdPipelineBarrier,c);
    {
        LOCK;
        for(uint32_t j=0;j<nb;j++) {
            event("buffer-barrier",key(c),key(v[j].buffer),0,v[j].srcAccessMask,v[j].dstAccessMask,v[j].size);
            event("barrier-stages-offset",key(c),key(v[j].buffer),0,a,b,v[j].offset);
        }
        auto cmd=commands.find(key(c));
        if(cmd!=commands.end() && cmd->second.matched)
            for(uint32_t j=0;j<nm;j++) log("global-barrier cmd=%" PRIx64 " stages=%x/%x access=%x/%x",
                key(c),a,b,m[j].srcAccessMask,m[j].dstAccessMask);
    }
    next(c,a,b,f,nm,m,nb,v,ni,i);
}
static void submission(VkQueue q,VkCommandBuffer c,uint32_t wait,uint32_t signal)
{
    LOCK; auto cmd=commands.find(key(c));
    if(cmd!=commands.end() && cmd->second.matched)
        log("submit queue=%" PRIx64 " cmd=%" PRIx64 " wait_count=%u signal_count=%u",key(q),key(c),wait,signal);
}
VKFN(VkResult, QueueSubmit,VkQueue q,uint32_t n,const VkSubmitInfo *s,VkFence f)
{
    NEXT(QueueSubmit,q);
    for(uint32_t i=0;i<n;i++) for(uint32_t j=0;j<s[i].commandBufferCount;j++)
        submission(q,s[i].pCommandBuffers[j],s[i].waitSemaphoreCount,s[i].signalSemaphoreCount);
    return next(q,n,s,f);
}
#define SUBMIT2(name) VKFN(VkResult,name,VkQueue q,uint32_t n,const VkSubmitInfo2 *s,VkFence f) { \
    NEXT(name,q); for(uint32_t i=0;i<n;i++) for(uint32_t j=0;j<s[i].commandBufferInfoCount;j++) \
      submission(q,s[i].pCommandBufferInfos[j].commandBuffer,s[i].waitSemaphoreInfoCount,s[i].signalSemaphoreInfoCount); \
    return next(q,n,s,f); }
SUBMIT2(QueueSubmit2)
SUBMIT2(QueueSubmit2KHR)

VKFN(void, CmdUpdateBuffer, VkCommandBuffer c, VkBuffer b, VkDeviceSize off, VkDeviceSize size, const void *data)
{
    NEXT(CmdUpdateBuffer,c);
    { LOCK; event("update",key(c),key(b),0,off,0,size); }
    next(c,b,off,size,data);
}
static PFN_vkVoidFunction device_hook(const char *name)
{
#define HOOK(fn) if (!strcmp(name, "vk" #fn)) return reinterpret_cast<PFN_vkVoidFunction>(layer_##fn)
    HOOK(DestroyDevice);
    HOOK(CreateShaderModule);
    HOOK(DestroyShaderModule);
    HOOK(CreateComputePipelines);
    HOOK(CreateGraphicsPipelines);
    HOOK(DestroyPipeline);
    HOOK(CreateBuffer);
    HOOK(DestroyBuffer);
    HOOK(BindBufferMemory);
    HOOK(AllocateMemory);
    HOOK(FreeMemory);
    HOOK(MapMemory);
    HOOK(UnmapMemory);
    HOOK(GetDescriptorEXT);
    HOOK(UpdateDescriptorSets);
    HOOK(BeginCommandBuffer);
    HOOK(FreeCommandBuffers);
    HOOK(CmdBindPipeline);
    HOOK(CmdBindDescriptorSets);
    HOOK(CmdBindDescriptorBuffersEXT);
    HOOK(CmdSetDescriptorBufferOffsetsEXT);
    HOOK(CmdPushConstants);
    HOOK(CmdDispatch);
    HOOK(CmdDraw);
    HOOK(CmdDrawIndexed);
    HOOK(CmdDispatchIndirect);
    HOOK(CmdFillBuffer);
    HOOK(CmdCopyBuffer);
    HOOK(CmdPipelineBarrier);
    HOOK(QueueSubmit);
    HOOK(BindBufferMemory2);
    HOOK(BindBufferMemory2KHR);
    HOOK(GetBufferDeviceAddress);
    HOOK(GetBufferDeviceAddressKHR);
    HOOK(MapMemory2KHR);
    HOOK(UnmapMemory2KHR);
    HOOK(CmdDrawIndirect);
    HOOK(CmdDrawIndexedIndirect);
    HOOK(CmdDrawIndirectCount);
    HOOK(CmdDrawIndirectCountKHR);
    HOOK(CmdDrawIndexedIndirectCount);
    HOOK(CmdDrawIndexedIndirectCountKHR);
    HOOK(CmdCopyBuffer2);
    HOOK(CmdCopyBuffer2KHR);
    HOOK(CmdPipelineBarrier2);
    HOOK(CmdPipelineBarrier2KHR);
    HOOK(QueueSubmit2);
    HOOK(QueueSubmit2KHR);
    HOOK(CmdUpdateBuffer);

    return nullptr;
}

EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetDeviceProcAddr(VkDevice d, const char *name)
{
    if (!strcmp(name,"vkGetDeviceProcAddr")) return reinterpret_cast<PFN_vkVoidFunction>(vkGetDeviceProcAddr);
    if (!d) return nullptr;
    auto next = device_proc<PFN_vkVoidFunction>(d,name);
    if (next)
        if (auto hook = device_hook(name)) return hook;
    return next;
}

EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance inst, const char *name)
{
    if (!strcmp(name,"vkGetInstanceProcAddr")) return reinterpret_cast<PFN_vkVoidFunction>(vkGetInstanceProcAddr);
    HOOK(CreateInstance);
    if (!inst) return nullptr;
    if (!strcmp(name,"vkGetDeviceProcAddr")) return reinterpret_cast<PFN_vkVoidFunction>(vkGetDeviceProcAddr);
    HOOK(DestroyInstance);
    HOOK(EnumeratePhysicalDevices);
    HOOK(CreateDevice);
    auto i = instance_for(dispatch(inst));
    auto next = i.gipa ? i.gipa(inst,name) : nullptr;
    if (next)
        if (auto hook = device_hook(name)) return hook;
    return next;
}
#undef HOOK

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL physical_proc(VkInstance inst, const char *name)
{
    auto i = instance_for(dispatch(inst));
    return i.phys ? i.phys(inst,name) : nullptr;
}

EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkNegotiateLoaderLayerInterfaceVersion(VkNegotiateLayerInterface *i)
{
    if (!i || i->sType != LAYER_NEGOTIATE_INTERFACE_STRUCT || !i->loaderLayerInterfaceVersion)
        return VK_ERROR_INITIALIZATION_FAILED;
    i->loaderLayerInterfaceVersion = std::min(i->loaderLayerInterfaceVersion, 2u);
    if (i->loaderLayerInterfaceVersion == 2) {
        i->pfnGetInstanceProcAddr = vkGetInstanceProcAddr;
        i->pfnGetDeviceProcAddr = vkGetDeviceProcAddr;
        i->pfnGetPhysicalDeviceProcAddr = physical_proc;
    }
    return VK_SUCCESS;
}

EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceLayerProperties(uint32_t *count, VkLayerProperties *props)
{
    if (!props) { *count = 1; return VK_SUCCESS; }
    if (!*count) return VK_INCOMPLETE;
    *count = 1;
    *props = {};
    strcpy(props->layerName,layer_name);
    strcpy(props->description,"RE9 bounded Vulkan visibility trace");
    props->specVersion = VK_API_VERSION_1_3;
    props->implementationVersion = 1;
    return VK_SUCCESS;
}

EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceExtensionProperties(
    const char *name, uint32_t *count, VkExtensionProperties *)
{
    if (name && strcmp(name,layer_name)) return VK_ERROR_LAYER_NOT_PRESENT;
    *count = 0;
    return VK_SUCCESS;
}

EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateDeviceLayerProperties(
    VkPhysicalDevice, uint32_t *count, VkLayerProperties *props)
{
    return vkEnumerateInstanceLayerProperties(count,props);
}

EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateDeviceExtensionProperties(
    VkPhysicalDevice, const char *name, uint32_t *count, VkExtensionProperties *props)
{
    return vkEnumerateInstanceExtensionProperties(name,count,props);
}
