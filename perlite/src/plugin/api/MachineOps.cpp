#include "plugin/api/Ops.hpp"

#include "plugin/ContentRegistry.hpp"
#include "server/blocks/LevelBlocks.hpp"
#include "world/container/ContainerWindows.hpp"
#include "world/container/Containers.hpp"

namespace perlin::server::api {
    using abi::Op;

    namespace {
        // The container of a block that the plugin added, or null.
        BlockContainer* OwnedMachine(const std::string& plugin, const ContentRegistry& content,
                                     const LevelBlocks& blocks, Containers& containers,
                                     const abi::MachinePosition& p) {
            const BlockPos at{static_cast<int>(p.dimension), p.x, p.y, p.z};
            const auto block = blocks.Read(at);
            const abi::ContentEntry* entry =
                block ? content.Find(BlockRegistry::Instance().Name(*block)) : nullptr;
            return entry && entry->owner == plugin && entry->kind == "block" ? containers.At(at) : nullptr;
        }
    }

    void AddMachineOps(Ops& ops, const ContentRegistry& content, const LevelBlocks& blocks,
                       Containers& containers, ContainerWindows& windows) {
        ops.Handle<Op::MachineRead>(
            [&](PluginCall& c, const abi::MachinePosition& r) -> Result<abi::MachineState> {
                auto* machine = OwnedMachine(c.plugin, content, blocks, containers, r);
                if (!machine)
                    return Fail(Status::NotFound);
                abi::MachineState state;
                state.block =
                    BlockRegistry::Instance().Name(blocks.Read(machine->at).value_or(BlockRegistry::kAir));
                state.data = machine->modData;
                for (const auto& slot : machine->slots)
                    state.slots.push_back(ItemOf(slot));
                return state;
            });
        ops.Handle<Op::MachineWrite>([&](PluginCall& c, const abi::MachineWriteRequest& r) -> Result<void> {
            if (r.data.size() > 4096 || r.slot < -1)
                return Fail(Status::BadArguments);
            auto* machine = OwnedMachine(c.plugin, content, blocks, containers, r.position);
            if (!machine)
                return Fail(Status::NotFound);
            if (r.slot >= 0) {
                if (static_cast<size_t>(r.slot) >= machine->slots.size() || r.item.damage > 65535 ||
                    (r.item.count != 0 && r.item.name.empty()))
                    return Fail(Status::BadArguments);
                auto stack = StackOf(r.item);
                if (!stack || r.item.count > static_cast<uint32_t>(MaxStack(stack->networkId)))
                    return Fail(Status::BadArguments);
                machine->slots[r.slot] = std::move(*stack);
            }
            machine->modData = r.data;
            if (r.slot >= 0)
                windows.Push(*machine, ContainerNews::Slots);
            return {};
        });
    }
}
