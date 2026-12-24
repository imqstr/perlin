#include "plugin/api/Ops.hpp"

#include "host/PluginDataCodec.hpp"

namespace perlin::server::api {
    using abi::Op;

    namespace {
        Result<void> Done(Status status) {
            if (status != Status::Ok)
                return Fail(status);
            return {};
        }
    }

    void AddJobOps(Ops& ops, mods::PluginAsync& jobs) {
        ops.Handle<Op::TimerSet>([&](PluginCall& c, const abi::TimerSpec& r) -> Result<void> {
            return Done(jobs.SetTimer(c.plugin, r));
        });
        ops.Handle<Op::TimerList>([&](PluginCall& c) -> Result<abi::TimerListResponse> {
            return jobs.ListTimers(c.plugin);
        });
        ops.Handle<Op::TimerAcknowledge>(
            [&](PluginCall& c, const abi::TimerAcknowledgeRequest& r) -> Result<void> {
                return Done(jobs.AckTimer(c.plugin, r.id, r.count));
            });
        ops.Handle<Op::TimerCancel>([&](PluginCall& c, const abi::TimerCancelRequest& r) -> Result<void> {
            return Done(jobs.CancelTimer(c.plugin, r.id));
        });
        ops.Handle<Op::DataJobSubmit>([&](PluginCall& c, const abi::DataJobSpec& r) -> Result<void> {
            return Done(jobs.Submit(c.plugin, r));
        });
        ops.Handle<Op::DataJobList>([&](PluginCall& c) -> Result<abi::DataJobListResponse> {
            return jobs.List(c.plugin);
        });
        ops.Handle<Op::DataJobGet>(
            [&](PluginCall& c, const abi::DataJobGetRequest& r) -> Result<abi::DataJobResult> {
                return jobs.Get(c.plugin, r.id);
            });
        ops.Handle<Op::DataJobCancel>([&](PluginCall& c, const abi::DataJobCancelRequest& r) -> Result<void> {
            return Done(jobs.Cancel(c.plugin, r.id));
        });
        ops.Handle<Op::DataJobRelease>(
            [&](PluginCall& c, const abi::DataJobReleaseRequest& r) -> Result<void> {
                return Done(jobs.Release(c.plugin, r.id));
            });
    }
}
