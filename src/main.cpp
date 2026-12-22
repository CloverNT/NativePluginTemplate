#include <CloverNT/API/CloverNT.hpp>
#include <CloverNT/API/Events/BuiltInEvents.hpp>
#include <CloverNT/API/Memory/Memory.hpp>

#include <format>
#include <string>
#include <string_view>
#include <vector>

using namespace CloverNT;

namespace {

struct PluginSettings {
    std::string greeting = "Hello from CloverNT Native!";
    bool        verbose  = true;
};

class MyNativePlugin : public Plugin::PluginBase {
public:
    bool load() {
        mSubscriptions.clear();

        const auto hostEnv = env();
        const auto cfg     = config(PluginSettings{});

        logger().info("loaded from {} (mode={}, qq={})", directory().string(), hostEnv.mode, hostEnv.qqVersion);

        if (const auto host = Memory::FindModule()) {
            logger().info("host module '{}' @ {:#x}, {} bytes", host->name(), host->base(), host->size());
        }

        // Expose a cross-language RPC endpoint callable from C++ peers, JS main, or renderer
        auto rpc = bridge().handle(
                "ping",
                [greeting = cfg.get().greeting, pluginName = std::string{name()}]() -> std::string {
                    return std::format("{} ({})", greeting, pluginName);
                },
                Bridge::HandleOptions{
                        .visibility = Bridge::Visibility::Public,
                        .exposure   = Bridge::Exposure::Renderer,
                });
        if (!rpc) {
            logger().error("failed to register bridge endpoint: {}", rpc.error().message);
            return false;
        }
        mBridgeHandles.push_back(std::move(*rpc));

        // Subscribe to QQNT session ready event (works in both desktop and headless modes)
        auto readySub = events().on<Event::Events::Ready>([this](const Event::ReadyEvent& ev) {
            logger().info("NT session ready: {} ({})", ev.nickname, ev.uin);
        });
        if (!readySub) {
            logger().error("failed to subscribe to Ready: {}", readySub.error().message);
            return false;
        }
        mSubscriptions.push_back(std::move(*readySub));

        if (cfg.get().verbose) {
            auto dllSub = events().on<Event::Events::DllLoad>([this](const Event::DllLoadInfo& info) {
                if (std::string_view{info.baseName}.ends_with(".node")) {
                    logger().info("node addon loaded: {} @ {:#x} ({} bytes)",
                                  info.baseName,
                                  info.baseAddress,
                                  info.imageSize);
                }
            });
            if (!dllSub) {
                logger().error("failed to subscribe to DllLoad: {}", dllSub.error().message);
                return false;
            }
            mSubscriptions.push_back(std::move(*dllSub));
        }

        auto packetSub = events().once<Event::Events::PacketRecv>(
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

        return true;
    }

    bool unload() {
        mBridgeHandles.clear();
        mSubscriptions.clear();
        logger().info("unloaded");
        return true;
    }

private:
    std::vector<Event::ScopedSubscription> mSubscriptions;
    std::vector<Bridge::ScopedHandle>      mBridgeHandles;
};

} // namespace

CloverNT_REGISTER_PLUGIN(MyNativePlugin)
