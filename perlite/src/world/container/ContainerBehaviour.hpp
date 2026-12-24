#pragma once
#include "util/Nbt.hpp"
#include "protocol/Packets.hpp"
#include "world/container/BlockContainer.hpp"

#include <cstdint>
#include <vector>

namespace perlin::server {
    class Session;

    // Numbers for the stacks that no player's inventory has numbered.
    class StackIds {
    public:
        int32_t Next() {
            next = next == INT32_MAX ? 0x40000000 : next + 1;
            return next;
        }

    private:
        int32_t next = 0x40000000;
    };

    // What the clients that look into a container must hear.
    enum class ContainerNews : uint8_t { None, Progress, Slots };

    // What one kind of container does.
    class ContainerBehaviour {
    public:
        struct Shape {
            int slots = 0;
            proto::WindowType window = proto::WindowType::Container;
            proto::ContainerSlotType slotType = proto::ContainerSlotType::Container;
            const char* actorId = ""; // the block actor's id in the world's files
        };

        explicit ContainerBehaviour(const Shape& shape) : shape(shape) {}
        virtual ~ContainerBehaviour() = default;

        const Shape shape;

        virtual ContainerNews Tick(BlockContainer&) {
            return ContainerNews::None;
        }
        // The tick of a hopper, dropper, dispenser or crafter, after all other containers.
        virtual void Run(BlockContainer&, uint16_t /*block*/, bool /*powered*/) {}

        // Puts in up to `count` of the stack through a face and tells how many fitted.
        virtual int Accept(BlockContainer& c, const ItemStack& stack, int count, int face, StackIds& ids);
        // The slots a hopper below may empty.
        virtual std::vector<int> Outputs(const BlockContainer&) const {
            return {};
        }
        virtual void IngredientChanged(BlockContainer&) {}
        // What a comparator reads from it.
        virtual int Reading(const BlockContainer& c) const;

        virtual bool CanOpen(const BlockContainer&) const {
            return true;
        }
        virtual void SendProgress(Session&, const BlockContainer&) const {}
        virtual const char* LidSound(bool /*opening*/) const {
            return nullptr;
        }
        // The fields of the block actor that clients draw. Empty when there is nothing to show.
        virtual bool WriteActor(nbt::Writer&, const BlockContainer&) const {
            return false;
        }
        virtual void Save(const BlockContainer&, nbt::Value&) const {}
        virtual void Load(BlockContainer&, const nbt::Value&) const {}

    protected:
        // The slots an item may go to through a face.
        virtual std::vector<int> Inputs(const BlockContainer&, const ItemStack&, int /*face*/) const {
            return {};
        }
        virtual int Limit(int /*slot*/, int16_t item) const {
            return MaxStack(item);
        }
    };

    // Every slot takes and gives everything.
    class StorageBehaviour : public ContainerBehaviour {
    public:
        using ContainerBehaviour::ContainerBehaviour;

        std::vector<int> Outputs(const BlockContainer& c) const override;

    protected:
        std::vector<int> Inputs(const BlockContainer& c, const ItemStack& item, int face) const override;
    };
}
