#include <CloverNT/API/Events/Event.hpp>
#include <CloverNT/API/Logger.hpp>
#include <CloverNT/API/Memory/Memory.hpp>
#include <CloverNT/API/Plugin/PluginBase.hpp>
#include <CloverNT/API/Plugin/RegisterHelper.hpp>

#include <vector>

using namespace CloverNT;

namespace {

class MyNativePlugin : public Plugin::PluginBase {
public:
    bool load() {
        mSubscriptions.clear();
        logger().info("loaded from {}", directory().string());

        if (const auto host = Memory::findModule()) {
            logger().info("host module '{}' @ {:#x}, {} bytes", host->name(), host->base(), host->size());
        }

        auto dllSub = Event::EventBus::on<Event::Events::DllLoad>([this](const Event::DllLoadInfo& info) {
            if (info.baseName.ends_with(".node")) {
                logger().info(
                        "node addon loaded: {} @ {:#x} ({} bytes)", info.baseName, info.baseAddress, info.imageSize);
            }
        });
        if (!dllSub) {
            logger().error("failed to subscribe to DllLoad: {}", dllSub.error().message);
            return false;
        }
        mSubscriptions.push_back(std::move(*dllSub));

        auto packetSub = Event::EventBus::once<Event::Events::PacketRecv>(
                [this](const Nt::Packet& packet, const Event::ReadOnlyEventContext& ctx) {
                    logger().info("first packet received: {} ({} bytes, cancelled={})",
                                  packet.command,
                                  packet.body.size(),
                                  ctx.isCancelled());
                },
                Event::EventPriority::Monitor);
        if (!packetSub) {
            logger().error("failed to subscribe to PacketRecv: {}", packetSub.error().message);
            return false;
        }
        mSubscriptions.push_back(std::move(*packetSub));

        if (auto res = Event::EventBus::emit("ready", directory().string()); !res) {
            logger().warn("failed to emit ready event: {}", res.error().message);
        }

        return true;
    }

    bool unload() {
        mSubscriptions.clear();
        logger().info("unloaded");
        return true;
    }

private:
    std::vector<Event::ScopedSubscription> mSubscriptions;
};

} // namespace

CloverNT_REGISTER_PLUGIN(MyNativePlugin)
