#include "client/systems/mods/ModInternal.hpp"
#include <algorithm>
namespace perlin::mods {
    namespace {
        constexpr size_t kMaxQueuedTasks = 16;
        constexpr size_t kMaxPublishedServices = 32;
        constexpr size_t kMaxListedServices = 1024;
    }

    void ModManager::RegisterExtensionOps() {
        using abi::Op;
        using abi::Status;
        Handle<Op::AsyncFramesSet>([](CallContext& ctx, const abi::AsyncFramesSetRequest& req) {
            static_cast<Plugin*>(ctx.user)->asyncFrames = req.enabled;
            return Status::Ok;
        });
        Handle<Op::AsyncTaskSubmit>([](CallContext& ctx, const abi::AsyncWork& req) {
            if (!req.id || req.input.size() > kMaxTaskInputBytes)
                return Status::BadArguments;
            auto& mod = *static_cast<Plugin*>(ctx.user);
            if (!mod.subs.Has(abi::Event::AsyncTask))
                return Status::Unavailable;
            std::lock_guard lock(mod.job.mutex);
            auto& tasks = mod.job.tasks;
            if (tasks.size() >= kMaxQueuedTasks ||
                std::ranges::find(tasks, req.id, &abi::AsyncWork::id) != tasks.end())
                return Status::Failed;
            tasks.push_back(req);
            return Status::Ok;
        });
        Handle<Op::AsyncTaskCancel>([](CallContext& ctx, const abi::AsyncTaskCancelRequest& req) {
            auto& job = static_cast<Plugin*>(ctx.user)->job;
            std::lock_guard lock(job.mutex);
            const auto removed = std::erase_if(job.tasks, [&](const auto& task) {
                return task.id == req.id;
            });
            return removed ? Status::Ok : Status::NotFound;
        });
        const auto valid = [](const std::string& s) {
            return !s.empty() && s.size() <= 128 && std::ranges::all_of(s, [](unsigned char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                       c == ':' || c == '.' || c == '_' || c == '-' || c == '/';
            });
        };
        Register(Op::ServicePublish, [this, valid](CallContext& ctx, abi::Reader& in, abi::Writer&) {
            const auto req = in.read<abi::PluginService>();
            if (!in.Ok() || in.Remaining() != 0 || !valid(req.name) || !valid(req.channel) || !req.version ||
                req.description.size() > 512)
                return Status::BadArguments;
            std::lock_guard lock(mutex);
            auto& services = static_cast<Plugin*>(ctx.user)->reg.services;
            if (!services.contains(req.name) && services.size() >= kMaxPublishedServices)
                return Status::Failed;
            services[req.name] = req;
            return Status::Ok;
        });
        Handle<Op::ServiceRemove>([this](CallContext& ctx, const abi::ServiceRemoveRequest& req) {
            std::lock_guard lock(mutex);
            return static_cast<Plugin*>(ctx.user)->reg.services.erase(req.name) ? Status::Ok
                                                                                : Status::NotFound;
        });
        Handle<Op::ServiceList>([this](CallContext&, const abi::ServiceListRequest& req) {
            abi::ServiceListResponse out;
            std::lock_guard lock(mutex);
            for (const auto& mod : mods)
                if (mod->loaded && !mod->revoked) {
                    for (const auto& [name, service] : mod->reg.services)
                        if (req.name.empty() || req.name == name) {
                            if (out.services.size() >= kMaxListedServices)
                                return out;
                            out.services.push_back({mod->name, service});
                        }
                }
            return out;
        });
        Handle<Op::PluginProfileGet>([](CallContext& ctx) {
            auto& p = *static_cast<Plugin*>(ctx.user);
            return abi::PluginProfile{p.profileEnabled.load(), p.events.load(),       p.eventNanos.load(),
                                      p.maxEventNanos.load(),  p.hostCalls.load(),    p.hostNanos.load(),
                                      p.requestBytes.load(),   p.responseBytes.load()};
        });
        Handle<Op::PluginProfileReset>([](CallContext& ctx) {
            static_cast<Plugin*>(ctx.user)->ResetProfile();
            return Status::Ok;
        });
        Handle<Op::PluginProfileEnable>([](CallContext& ctx, const abi::PluginProfileEnableRequest& req) {
            static_cast<Plugin*>(ctx.user)->profileEnabled.store(req.enabled, std::memory_order_relaxed);
            return Status::Ok;
        });
        Handle<Op::PluginReloadSelf>([this](CallContext& ctx) {
            // Never unload on a guest worker. Calls during Load are rejected to prevent an accidental boot loop.
            if (!static_cast<Plugin*>(ctx.user)->loaded)
                return Status::Unavailable;
            std::lock_guard lock(mutex);
            if (std::ranges::find(reloadNames, ctx.plugin) == reloadNames.end())
                reloadNames.push_back(ctx.plugin);
            lastScan = {};
            return Status::Ok;
        });
    }
}
