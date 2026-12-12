unsigned tu_re9_repair_mode()
{
    static const unsigned mode=[] {
        char p[PROP_VALUE_MAX]{};
        __system_property_get("debug.re9vis.shader",p);
        if (!strcmp(p,"nonuniform")) return RE9_NONUNIFORM;
        if (!strcmp(p,"atomic")) return RE9_ATOMIC;
        if (!strcmp(p,"both")) return RE9_BOTH;
        return RE9_OFF;
    }();
    return mode;
}

// Tracks the actual byte hash independently of the original producer label.
struct AuditModule { uint64_t source, effective; bool atomic; };
static std::unordered_map<uint64_t,AuditModule> audited_bytes;
static std::unordered_map<uint64_t,AuditModule> audited_ids;

static AuditModule audit_bytes(const void *data,size_t size)
{
    if (!data || (size!=15672 && size!=24432 && size!=15636 && size!=24396)) return {};
    auto h=hash(data,size);
    auto entry=audited_bytes.find(h);
    if (entry!=audited_bytes.end()) return entry->second;
    if (h==suspect_shader || h==UINT64_C(0xa364b03f109a0ac2)) return {h,h,true};
    return {};
}

unsigned tu_re9_audit_input(const VkPipelineShaderStageCreateInfo *stage,
                            bool hit,uint64_t *source_hash)
{
    LOCK;
    AuditModule audit{};
    const char *path="identifier";
    if (stage->module) {
        auto module=vk_shader_module_from_handle(stage->module);
        audit=audit_bytes(module->data,module->size);
        path="module";
    } else {
        for (auto p=static_cast<const VkBaseInStructure *>(stage->pNext);p;p=p->pNext) {
            if (p->sType==VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO) {
                auto info=reinterpret_cast<const VkShaderModuleCreateInfo *>(p);
                audit=audit_bytes(info->pCode,info->codeSize);
                path="inline";
                break;
            }
            if (p->sType==VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_MODULE_IDENTIFIER_CREATE_INFO_EXT) {
                auto id=reinterpret_cast<const VkPipelineShaderStageModuleIdentifierCreateInfoEXT *>(p);
                if (!id->identifierSize || id->identifierSize>VK_MAX_SHADER_MODULE_IDENTIFIER_SIZE_EXT)
                    continue;
                // The Turnip identifier is the full BLAKE3 of the effective
                // code. Byte-verify the same identifier cached by the wrapper.
                auto key_hash=hash(id->pIdentifier,id->identifierSize);
                auto found=audited_ids.find(key_hash);
                auto expected=identifier_cache.find(key_hash);
                if (found!=audited_ids.end() && expected!=identifier_cache.end() &&
                    expected->second.identifier.identifierSize==id->identifierSize &&
                    !memcmp(expected->second.identifier.identifier,id->pIdentifier,id->identifierSize))
                    audit=found->second;
            }
        }
    }
    *source_hash=audit.source;
    if (!audit.source) return 0;
    log("pipeline-input original=%016" PRIx64 " effective=%016" PRIx64 " spv_atomic64=%u mode=%u path=%s cache=%s",
        audit.source,audit.effective,audit.atomic,tu_re9_repair_mode(),path,hit?"hit":"miss");
    return audit.atomic ? 2 : 1;
}

static AuditModule audited_module_bytes(VkShaderModule handle)
{
    auto module=vk_shader_module_from_handle(handle);
    return audit_bytes(module->data,module->size);
}
