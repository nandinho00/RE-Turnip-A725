struct CachedShader {
    VkShaderModuleIdentifierEXT identifier;
    const Target *target;
};
static std::unordered_map<uint64_t,CachedShader> identifier_cache;
static unsigned opaque_stages;
static void remember_identifier(const VkShaderModuleIdentifierEXT *id,const Target *t)
{
    if (t && id->identifierSize && id->identifierSize<=VK_MAX_SHADER_MODULE_IDENTIFIER_SIZE_EXT)
        save(identifier_cache,hash(id->identifier,id->identifierSize),CachedShader{*id,t});
}
VKFN(void, GetShaderModuleIdentifierEXT,VkDevice d,VkShaderModule m,VkShaderModuleIdentifierEXT *out)
{
    NEXT(GetShaderModuleIdentifierEXT,d);
    next(d,m,out);
    LOCK;
    auto it=shaders.find(key(m));
    if (it!=shaders.end()) remember_identifier(out,it->second);
}
VKFN(void, GetShaderModuleCreateInfoIdentifierEXT,VkDevice d,const VkShaderModuleCreateInfo *info,
     VkShaderModuleIdentifierEXT *out)
{
    NEXT(GetShaderModuleCreateInfoIdentifierEXT,d);
    next(d,info,out);
    LOCK;
    remember_identifier(out,target(info));
}
static const Target *lookup_stage_identifier(const VkPipelineShaderStageModuleIdentifierCreateInfoEXT *id,
                                             VkShaderStageFlagBits stage)
{
    if (!id->identifierSize || id->identifierSize>VK_MAX_SHADER_MODULE_IDENTIFIER_SIZE_EXT)
        return nullptr;
    uint64_t key=hash(id->pIdentifier,id->identifierSize);
    auto it=identifier_cache.find(key);
    if (it!=identifier_cache.end() && it->second.identifier.identifierSize==id->identifierSize &&
        !memcmp(it->second.identifier.identifier,id->pIdentifier,id->identifierSize))
        return it->second.target;
    if (opaque_stages<32) {
        ++opaque_stages;
        log("opaque-shader-identifier stage=%x identifier_hash=%" PRIx64,stage,key);
    }
    return nullptr;
}
