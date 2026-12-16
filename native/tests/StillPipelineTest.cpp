#include "DrawTimingCore.h"
#include "StillCompletionCore.h"
#include "StillFenceCore.h"
#include "TestHarness.h"

#include <functional>

namespace Phantasm::Tests
{
    void RunStillPipelineTests()
    {
        using StillFenceCore::Fence;
        using StillFenceCore::Result;
        int submits = 0, waits = 0;
        auto accept = [&] { ++submits; return Result::Ok; };
        auto finish = [&] { ++waits; return Result::Ok; };
        auto fail = [] { return Result::Failed; };
        auto lost = [] { return Result::DeviceLost; };

        Fence fence;
        Check(fence.Finish(finish) && !waits, "fence: no wait at startup");
        Check(!fence.Run(fail, finish) && fence.Ready(), "fence: failed reset or refused submit stays idle");
        Check(fence.Finish(finish) && !waits, "fence: cleanup after refusal never waits for an absent signal");
        Check(fence.Run(accept, finish) && waits == 1, "fence: retry submits and waits once");
        Check(fence.Finish(finish) && waits == 1, "fence: trim after success needs no second wait");
        Check(!fence.Run(accept, fail) && fence.Pending(), "fence: a failed wait keeps submitted work alive");
        Check(!fence.Run(accept, finish) && submits == 2, "fence: no reuse with uncertain completion");
        Check(!fence.Finish(fail) && fence.Pending(), "fence: poll cannot retire work still pending");
        Check(fence.Finish(finish) && fence.Ready(), "fence: completed work can now retire");
        Check(!fence.Run(accept, lost) && !fence.Pending() && !fence.Ready(), "fence: device loss stops reuse");
        Check(!fence.Run(accept, finish) && submits == 3, "fence: a lost device is not submitted to again");
        fence = {};
        Check(!fence.Run(lost, finish) && !fence.Pending() && !fence.Ready(), "fence: loss on submit needs no wait");

        using Answer = std::function<void(bool)>;
        StillCompletionCore::Pending<Answer> pending;
        int success = 0, cancelled = 0;
        const auto deliver = [&](bool ok) { ok ? ++success : ++cancelled; };
        pending.Start(17, 3, deliver);
        pending.Start(18, 3, deliver);
        Check(!pending.Cancel(17, 4) && pending.Contains(17), "still: another client cannot cancel");
        if (auto answer = pending.Cancel(17, 3)) answer(false);
        if (auto late = pending.Take(17)) late(true);
        Check(cancelled == 1 && success == 0 && !pending.Cancel(17, 3),
              "still: cancellation wins once, including after handoff to NR");
        if (auto next = pending.Take(18)) next(true);
        Check(success == 1 && !pending.Cancel(18, 3) && !pending.Take(18),
              "still: subsequent capture finishes independently and only once");
        pending.Start(19, 3, deliver);
        pending.Start(20, 4, deliver);
        pending.Release(3);
        Check(!pending.Take(19) && pending.Contains(20) && cancelled == 1, "still: release silently removes only its client");
        pending.CancelAll([&](Answer& answer) {
            Check(!pending.Contains(20), "still: old work removed before a reentrant callback");
            pending.Start(21, 4, deliver);
            answer(false);
        });
        Check(!pending.Take(20) && cancelled == 2 && pending.Contains(21), "still: load drops late results but keeps new work");

        pending.Release(4);
        for (unsigned id = 31; id <= 35; ++id) pending.Start(id, 4, deliver);
        const auto running = pending.BeginNeural(31);
        const auto queued = pending.BeginNeural(32);
        const auto waiting = pending.BeginNeural(33);
        Check(!running.expired() && !queued.expired() && !waiting.expired() && pending.Full(),
              "neural: three outstanding images include work awaiting delivery");
        Check(pending.BeginNeural(34).expired() && pending.Contains(34), "neural: wait before capturing a fourth");
        pending.Cancel(32, 4);
        Check(queued.expired() && pending.Full(), "neural: cancellation suppresses work without freeing its memory slot early");
        Check(!pending.FinishNeural(32) && !pending.Full(), "neural: draining cancelled work frees the slot exactly once");
        const auto fourth = pending.BeginNeural(34);
        Check(!fourth.expired() && pending.Full() && !pending.FinishNeural(32) && pending.Full(),
              "neural: stale completion cannot free another slot");
        Check(pending.FinishNeural(31) && running.expired() && !pending.Full(), "neural: delivery releases ownership");
        pending.Release(4);
        Check(fourth.expired() && waiting.expired(), "neural: client release expires queued jobs");
        pending.FinishNeural(33);
        pending.FinishNeural(34);
        pending.Start(36, 5, deliver);
        const auto beforeLoad = pending.BeginNeural(36);
        pending.CancelAll([](Answer&) {});
        Check(beforeLoad.expired() && !pending.FinishNeural(36), "neural: save change drops pending results");

        using namespace DrawTimingCore;
        using namespace std::chrono_literals;
        const Clock::time_point t{};
        Timer live{ { 8, 123 }, t };
        live.Enter(&Frame::passes, t + 1ms);
        live.Enter(&Frame::stills, t + 3ms);
        live.Enter(&Frame::neural, t + 4ms);
        live.Enter(&Frame::publish, t + 14ms);
        live.Enter(&Frame::setup, t + 15ms);
        Check(live.frame.Total() == 15 && live.frame.neural == 10 && live.frame.publish == 1,
              "draw: subtract adjacent marks for individual CPU stages");
        Timer shot{ { 0, 456 }, t };
        shot.Enter(&Frame::stills, t + 2ms);
        shot.Enter(&Frame::setup, t + 12ms);
        shot.frame.create = 1;
        shot.frame.copy = 1;
        shot.frame.map = 6;
        shot.frame.rows = 1;
        Check(shot.frame.Readback() == 9 && shot.frame.Total() == 12, "draw: readback is already included in stills");
        Peak peak;
        peak.Note(shot.frame);
        peak.Note(live.frame);
        Check(peak.worst.view == 8 && peak.worst.form == 123 && peak.worst.neural == 10,
              "draw: keep the right view and stage split for the worst draw");
        Check(peak.readback.view == 0 && peak.readback.form == 456 && peak.readback.map == 6,
              "draw: a faster shot can have the slowest readback");
        peak = {};
        Check(peak.worst.Total() == 0 && peak.readback.Readback() == 0, "draw: peaks reset together");
    }
}
