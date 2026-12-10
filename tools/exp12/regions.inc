struct Region {
    uint64_t memory{}, buffer{}, offset{}, size{}, address{}, allocation{};
};

static std::array<Region,32> regions;
static unsigned region_count;
static std::unordered_map<uint64_t,uint64_t> allocation_ids;
static uint64_t allocation_serial;

static Region region_of(View v)
{
    auto buffer = v.buffer ? v.buffer : buffer_at(v.address);
    auto found=buffers.find(buffer);
    if (found==buffers.end()) return {};
    const auto &b=found->second;
    if (!v.buffer) v.offset=v.address-b.address;
    if (v.offset>=b.size || b.offset>UINT64_MAX-v.offset) return {};
    uint64_t size=v.size==VK_WHOLE_SIZE ? b.size-v.offset : v.size;
    if (!size || size>b.size-v.offset) return {};
    auto allocation=allocation_ids.find(b.memory);
    if (allocation==allocation_ids.end()) return {};
    return {b.memory,buffer,b.offset+v.offset,size,b.address ? b.address+v.offset : 0,allocation->second};
}

static bool overlap(const Region &a,const Region &b)
{
    if (!a.memory || a.allocation!=b.allocation || !a.size || !b.size) return false;
    return a.offset<=b.offset ? b.offset-a.offset<a.size : a.offset-b.offset<b.size;
}

static bool observed(const Region &r)
{
    for (unsigned i=0;i<region_count;i++) if (overlap(regions[i],r)) return true;
    return false;
}

struct Writer {
    Region region;
    uint64_t shader,cmd,pipeline,serial,order;
    uint32_t slot;
    const char *op;
};
static std::array<Writer,4096> previous_writers;
static uint64_t writer_serial;
static unsigned writer_logs, transfer_logs, barrier_logs, reader_logs, sync_logs;
static std::unordered_map<ViewKey,unsigned,ViewHash> writer_repetitions;

static void report_writer(const Writer &w)
{
    if (writer_logs>=480) return;
    auto k=ViewKey{w.shader,uint32_t(w.region.allocation)};
    auto repetition=writer_repetitions.find(k);
    if (repetition==writer_repetitions.end()) repetition=writer_repetitions.emplace(k,0).first;
    if (repetition->second>=8) return;
    ++repetition->second;
    ++writer_logs;
    log("writer-candidate spv=%" PRIx64 " cmd=%" PRIx64 " pipeline=%" PRIx64
        " op=%s slot=%u memory=%" PRIx64 " offset=%" PRIu64 " size=%" PRIu64
        " address=%" PRIx64 " order=%" PRIu64,
        w.shader,w.cmd,w.pipeline,w.op,w.slot,w.region.memory,w.region.offset,w.region.size,
        w.region.address,w.order);
}

static Region event_region(const Event &e, bool destination)
{
    if (!strcmp(e.op,"copy"))
        return region_of({destination ? e.b : e.a,destination ? e.y : e.x,e.size,0});
    if (destination) return {};
    if (!strcmp(e.op,"fill-address"))
        return region_of({0,0,e.size,e.x});
    if (!strcmp(e.op,"fill") || !strcmp(e.op,"update"))
        return region_of({e.a,e.x,e.size,0});
    if (!strcmp(e.op,"buffer-barrier"))
        return region_of({e.a,e.x,e.size,0});
    return {};
}

struct RegionEvent { Event event; Region source,destination; uint64_t order; };
static std::array<RegionEvent,32768> history;

static void report_event(const RegionEvent &record,const Region *new_region)
{
    const auto &e=record.event;
    const bool barrier=!strcmp(e.op,"buffer-barrier");
    auto &budget=barrier ? barrier_logs : transfer_logs;
    if (budget>=(barrier ? 64u : 280u)) return;
    const Region &a=record.source, &b=record.destination;
    if (new_region ? !overlap(*new_region,a) && !overlap(*new_region,b) :
                     !observed(a) && !observed(b)) return;
    ++budget;
    log("range-event order=%" PRIu64 " record=%u src=%" PRIx64 ":%" PRIu64
        " dst=%" PRIx64 ":%" PRIu64,record.order,e.serial,a.memory,a.offset,b.memory,b.offset);
    emit(e);
}

static void record_region_event(Event e)
{
    RegionEvent record{e,event_region(e,false),event_region(e,true),++trace_order};
    history[e.serial%history.size()]=record;
    report_event(record,nullptr);
}

static void add_region(const Region &r)
{
    if (!r.memory || region_count>=regions.size()) return;
    for (unsigned i=0;i<region_count;i++)
        if (regions[i].memory==r.memory && regions[i].offset==r.offset &&
            regions[i].size==r.size) return;
    regions[region_count++]=r;
    log("visibility-region memory=%" PRIx64 " buffer=%" PRIx64 " address=%" PRIx64
        " offset=%" PRIu64 " size=%" PRIu64,r.memory,r.buffer,r.address,r.offset,r.size);
    auto first=history_serial>=history.size() ? history_serial-history.size()+1 : 1;
    for (unsigned n=first;n<=history_serial;++n) {
        const auto &e=history[n%history.size()];
        if (e.event.serial==n) report_event(e,&r);
    }
    const auto oldest=writer_serial>=previous_writers.size() ? writer_serial-previous_writers.size()+1 : 1;
    for (uint64_t n=oldest;n<=writer_serial;++n) {
        const auto &w=previous_writers[n%previous_writers.size()];
        if (w.serial==n && overlap(r,w.region)) report_writer(w);
    }
}

static bool descriptor_slot(VkCommandBuffer cb,const Command &c,bool compute,uint32_t slot,View *out)
{
    uint64_t set=compute ? c.compute_set : c.graphics_set;
    if (set) {
        auto v=views.find({set,slot});
        if (v==views.end()) return false;
        *out=v->second;
        return true;
    }
    uint64_t db=compute ? c.compute_db : c.graphics_db;
    uint32_t stride=compute ? c.compute_stride : c.graphics_stride;
    if (!db || !stride || stride>256 || slot>(UINT64_MAX-db)/stride) return false;
    uint64_t address=db+uint64_t(stride)*slot;
    std::array<uint8_t,256> bytes{};
    if (!sample(buffer_at(address),address,bytes.data(),stride)) return false;
    for (size_t length=64;length<=stride;length+=64) {
        auto entry=descriptors.find(hash(bytes.data(),length));
        if (entry!=descriptors.end() && !entry->second.ambiguous &&
            entry->second.size==length && !memcmp(bytes.data(),entry->second.data.data(),length)) {
            *out=entry->second.view;
            return true;
        }
    }
    return decode_a7xx_ssbo(cb,bytes.data(),stride,out);
}

static void work(VkCommandBuffer cb,bool compute,const char *op)
{
    std::lock_guard<std::mutex> guard(mutex);
    auto state=commands.find(key(cb));
    if (state==commands.end()) return;
    auto &c=state->second;
    auto pipeline=compute ? c.compute : c.graphics;
    auto p=pipelines.find(pipeline);
    if (p==pipelines.end()) return;
    const auto &t=*p->second;
    if (writer_logs>=480 && reader_logs>=160) return;
    const auto words=compute ? c.compute_words : c.graphics_words;
    const auto mask=compute ? c.compute_mask : c.graphics_mask;
    const bool reader=t.hash==targets[4].hash || t.hash==targets[5].hash;
    auto inspect=[&](Index index) {
        if (index.word>=0 && !(mask & (1u<<index.word))) return;
        uint32_t slot=index.bias+(index.word>=0 ? words[index.word] : 0);
        View view{};
        Region r{};
        if (descriptor_slot(cb,c,compute,slot,&view)) r=region_of(view);
        if (reader) {
            if (reader_logs<160) {
                ++reader_logs;
                log("reader shader=%s spv=%" PRIx64 " cmd=%" PRIx64 " op=%s slot=%u resolved=%u order=%" PRIu64,
                    t.dxil,t.hash,key(cb),op,slot,r.memory!=0,++trace_order);
            }
            c.matched=true;
            add_region(r);
        } else if (r.memory) {
            Writer w{r,t.hash,key(cb),pipeline,++writer_serial,++trace_order,slot,op};
            const auto serial=writer_serial;
            previous_writers[serial%previous_writers.size()]=w;
            previous_writers[serial%previous_writers.size()].serial=serial;
            if (observed(r)) {
                c.matched=true;
                report_writer(w);
            }
        }
    };
    auto dynamic=writer_modules.find(t.hash);
    if (dynamic!=writer_modules.end()) {
        auto &indices=dynamic->second.indices;
        for (unsigned i=0;i<indices.count;i++) inspect(indices.slots[i]);
    } else inspect({int(t.word),t.bias});
}
