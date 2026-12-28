// PC: the Vulkan backend's memory (#4716): a few large VkDeviceMemory blocks per memory type, each handed out in pieces
// by a first-fit free list, instead of an allocation per buffer and image. GPUs cap the allocations a device may have
// (maxMemoryAllocationCount, 4096 on many desktop drivers) and GTA SA has thousands of textures; a block is also far
// cheaper to sub-allocate from than vkAllocateMemory is to call.
//
// Pools are kept apart by memory type and by whether they hold buffers (linear) or images (optimal tiling), so
// bufferImageGranularity never matters. A request of half a block or more gets a block of its own, freed with it. A
// host-visible block is mapped once, for as long as it lives. An empty block is freed when its pool has another empty
// one, so a scene change doesn't keep its peak forever.
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>

#include "RQVK.h"
#include "../../../../../platform/portlog.h"  // PortLog: the ports' log, written by its own thread (#5733)

namespace vk {

namespace {

struct Range
{
    VkDeviceSize offset, size;
};

struct Block
{
    VkDeviceMemory memory;
    void *mapped;
    VkDeviceSize size, used;
    bool dedicated;
    std::vector<Range> free;  // by offset, none touching another
};

struct Pool
{
    uint32_t type;
    bool linear;
    VkDeviceSize blockSize;
    std::vector<Block *> blocks;
};

VkPhysicalDeviceMemoryProperties memoryProperties;
std::vector<Pool> pools;

VkDeviceSize AlignUp(VkDeviceSize value, VkDeviceSize alignment) { return (value + alignment - 1) / alignment * alignment; }

// the first type of the bits with every flag of wanted, preferring one with every flag of preferred too
uint32_t FindType(uint32_t typeBits, VkMemoryPropertyFlags wanted, VkMemoryPropertyFlags preferred)
{
    uint32_t found = ~0u;
    for (uint32_t i = 0; i < memoryProperties.memoryTypeCount; i++)
    {
        VkMemoryPropertyFlags flags = memoryProperties.memoryTypes[i].propertyFlags;
        if (!(typeBits & (1u << i)) || (flags & wanted) != wanted)
            continue;
        if ((flags & preferred) == preferred)
            return i;
        if (found == ~0u)
            found = i;
    }
    return found;
}

// 64 MiB blocks, or an eighth of a smaller heap (a 256 MiB BAR heap gets 32 MiB ones)
VkDeviceSize BlockSize(uint32_t type)
{
    VkDeviceSize heap = memoryProperties.memoryHeaps[memoryProperties.memoryTypes[type].heapIndex].size;
    VkDeviceSize size = 64 << 20;
    while (size > (1 << 20) && size > heap / 8)
        size /= 2;
    return size;
}

Pool &PoolFor(uint32_t type, bool linear)
{
    for (size_t i = 0; i < pools.size(); i++)
    {
        if (pools[i].type == type && pools[i].linear == linear)
            return pools[i];
    }
    Pool pool;
    pool.type = type;
    pool.linear = linear;
    pool.blockSize = BlockSize(type);
    pools.push_back(pool);
    return pools.back();
}

Block *NewBlock(uint32_t type, VkDeviceSize size, bool dedicated)
{
    VkMemoryAllocateInfo allocate = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocate.allocationSize = size;
    allocate.memoryTypeIndex = type;
    VkDeviceMemory memory;
    if (vkAllocateMemory(device, &allocate, NULL, &memory) != VK_SUCCESS)
        return NULL;
    stats.memoryLive++;
    stats.memoryMade++;
    Block *block = new Block();
    block->memory = memory;
    block->mapped = NULL;
    block->size = size;
    block->used = 0;
    block->dedicated = dedicated;
    Range all = {0, size};
    block->free.push_back(all);
    if (memoryProperties.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
    {
        if (vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, &block->mapped) != VK_SUCCESS)
        {
            vkFreeMemory(device, memory, NULL);
            stats.memoryLive--;
            delete block;
            return NULL;
        }
    }
    if (statsEnabled)
        PortLogInfo("vkstats: block of %lu KiB in memory type %u%s\n", (unsigned long)(size >> 10), type,
                    dedicated ? " (its own)" : "");
    return block;
}

void DeleteBlock(Block *block)
{
    if (block->mapped)
        vkUnmapMemory(device, block->memory);
    vkFreeMemory(device, block->memory, NULL);
    stats.memoryLive--;
    delete block;
}

// a piece of the block, first fit
bool Take(Block *block, VkDeviceSize size, VkDeviceSize alignment, VkDeviceSize &offset)
{
    for (size_t i = 0; i < block->free.size(); i++)
    {
        Range &range = block->free[i];
        VkDeviceSize start = AlignUp(range.offset, alignment);
        if (start + size > range.offset + range.size)
            continue;
        VkDeviceSize end = start + size;
        VkDeviceSize rangeEnd = range.offset + range.size;
        // what's left before the piece (its alignment) and after it
        if (start > range.offset)
        {
            range.size = start - range.offset;
            if (end < rangeEnd)
            {
                Range after = {end, rangeEnd - end};
                block->free.insert(block->free.begin() + i + 1, after);
            }
        }
        else if (end < rangeEnd)
        {
            range.offset = end;
            range.size = rangeEnd - end;
        }
        else
            block->free.erase(block->free.begin() + i);
        block->used += size;
        offset = start;
        return true;
    }
    return false;
}

// the piece back into the free list, joined with its neighbours
void Give(Block *block, VkDeviceSize offset, VkDeviceSize size)
{
    std::vector<Range> &free = block->free;
    size_t i = 0;
    while (i < free.size() && free[i].offset < offset)
        i++;
    Range range = {offset, size};
    free.insert(free.begin() + i, range);
    if (i + 1 < free.size() && free[i].offset + free[i].size == free[i + 1].offset)
    {
        free[i].size += free[i + 1].size;
        free.erase(free.begin() + i + 1);
    }
    if (i > 0 && free[i - 1].offset + free[i - 1].size == free[i].offset)
    {
        free[i - 1].size += free[i].size;
        free.erase(free.begin() + i);
    }
    block->used -= size;
}

}  // namespace

void MemoryInit()
{
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProperties);
}

uint32_t MemoryType(uint32_t typeBits, VkMemoryPropertyFlags wanted) { return FindType(typeBits, wanted, wanted); }

// Render Scale's budget (#5816): the largest device-local heap's size
VkDeviceSize DeviceLocalHeapSize()
{
    VkDeviceSize largest = 0;
    for (uint32_t i = 0; i < memoryProperties.memoryHeapCount; i++)
        if ((memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) &&
            memoryProperties.memoryHeaps[i].size > largest)
            largest = memoryProperties.memoryHeaps[i].size;
    return largest;
}

bool HasMemory(VkMemoryPropertyFlags flags) { return FindType(~0u, flags, flags) != ~0u; }

bool AllocateMemory(const VkMemoryRequirements &requirements, MemoryUse use, bool linear, VKAllocation &allocation)
{
    uint32_t type = ~0u;
    switch (use)
    {
    case MEMORY_DEVICE:
        type = FindType(requirements.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        break;
    case MEMORY_SHARED:  // device-local and written by the host: an integrated GPU's (or a CPU's) memory
        type = FindType(requirements.memoryTypeBits,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        break;
    case MEMORY_UPLOAD:
        type = FindType(requirements.memoryTypeBits,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 0);
        break;
    case MEMORY_READBACK:
        type = FindType(requirements.memoryTypeBits,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        break;
    }
    if (type == ~0u)
    {
        PortLogInfo("renderer: Vulkan: no memory type for 0x%x (use %d)\n", requirements.memoryTypeBits, (int)use);
        return false;
    }
    Pool &pool = PoolFor(type, linear);
    VkDeviceSize alignment = requirements.alignment ? requirements.alignment : 1;
    Block *block = NULL;
    VkDeviceSize offset = 0;
    if (requirements.size >= pool.blockSize / 2)
    {
        block = NewBlock(type, requirements.size, true);
        if (block && !Take(block, requirements.size, alignment, offset))
        {
            DeleteBlock(block);
            block = NULL;
        }
        if (block)
            pool.blocks.push_back(block);
    }
    else
    {
        for (size_t i = 0; i < pool.blocks.size() && !block; i++)
        {
            if (!pool.blocks[i]->dedicated && pool.blocks[i]->size - pool.blocks[i]->used >= requirements.size &&
                Take(pool.blocks[i], requirements.size, alignment, offset))
                block = pool.blocks[i];
        }
        if (!block)
        {
            block = NewBlock(type, pool.blockSize, false);
            if (block)
            {
                pool.blocks.push_back(block);
                Take(block, requirements.size, alignment, offset);
            }
        }
    }
    if (!block)
    {
        PortLogWarn("renderer: Vulkan: out of memory for %lu KiB in memory type %u\n",
                    (unsigned long)(requirements.size >> 10), type);
        return false;
    }
    allocation.memory = block->memory;
    allocation.offset = offset;
    allocation.size = requirements.size;
    allocation.mapped = block->mapped ? (char *)block->mapped + offset : NULL;
    allocation.block = block;
    allocation.type = type;
    allocation.linear = linear;
    return true;
}

void FreeMemory(VKAllocation &allocation)
{
    if (!allocation.block)
        return;
    Block *block = (Block *)allocation.block;
    Pool &pool = PoolFor(allocation.type, allocation.linear);
    Give(block, allocation.offset, allocation.size);
    allocation = VKAllocation();
    if (block->used)
        return;
    // an empty block goes if it's its allocation's own, or if the pool has another empty one
    bool otherEmpty = false;
    for (size_t i = 0; i < pool.blocks.size(); i++)
    {
        if (pool.blocks[i] != block && !pool.blocks[i]->dedicated && !pool.blocks[i]->used)
            otherEmpty = true;
    }
    if (block->dedicated || otherEmpty)
    {
        pool.blocks.erase(std::find(pool.blocks.begin(), pool.blocks.end(), block));
        DeleteBlock(block);
    }
}

void MemoryShutdown()
{
    for (size_t p = 0; p < pools.size(); p++)
    {
        for (size_t i = 0; i < pools[p].blocks.size(); i++)
            DeleteBlock(pools[p].blocks[i]);
        pools[p].blocks.clear();
    }
}

}  // namespace vk
