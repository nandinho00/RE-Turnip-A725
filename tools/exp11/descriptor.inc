// FD7xx uses the A6XX_TEX_MEMOBJ buffer layout. Decode only a candidate
// address/range, then require Turnip to reproduce the entire descriptor.
static bool decode_a7xx_ssbo(VkCommandBuffer cb, const uint8_t *bytes,
                              size_t stride, View *view)
{
    auto cmd=tu_cmd_buffer_from_handle(cb);
    auto device=cmd->device;
    auto pdev=device->physical_device;
    if (fd_dev_gen(&pdev->dev_id)!=7 || !originals.at(&device->vk).GetDescriptorEXT)
        return false;
    const auto &props=pdev->info->props;
    const bool emulate=pdev->compiler_options.enable_ssbo_emulation;
    const unsigned count=1+(props.storage_16bit && !props.has_isam_v)+props.storage_8bit;
    const unsigned size=64*count;
    if (stride < size) return false;

    // Use the byte descriptor when available, otherwise use the first format.
    uint32_t desc[16];
    const unsigned element=props.storage_8bit ? 1 : props.storage_16bit ? 2 : 4;
    memcpy(desc,bytes+(props.storage_8bit ? size-64 : 0),sizeof(desc));
    uint64_t address = (uint64_t(desc[5]) << 32) | desc[4];
    address += ((desc[2] >> 16) & 63u) * element;
    uint64_t range = uint64_t(desc[1] & 0x3fffffffu)*element;
    if (emulate) {
        address=(uint64_t(desc[12]) << 32) | desc[11];
        range=((uint64_t(desc[8] & 0x1ffffu) << 26) | (desc[7] & 0x7ffffffu)) >> 6;
    }
    auto buffer=buffer_at(address);
    if (!buffer) return false;
    const auto &resource=buffers.at(buffer);
    if (!range || range > resource.size-(address-resource.address)) return false;

    VkDescriptorAddressInfoEXT location{};
    location.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_ADDRESS_INFO_EXT;
    location.address=address;
    location.range=range;
    VkDescriptorGetInfoEXT info{};
    info.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_GET_INFO_EXT;
    info.type=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    info.data.pStorageBuffer=&location;
    uint32_t expected[48]{};
    originals.at(&device->vk).GetDescriptorEXT(tu_device_to_handle(device),&info,size,expected);
    if (memcmp(expected,bytes,size)) return false;
    *view={0,0,range,address};
    return true;
}
