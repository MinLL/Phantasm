#include "LiveNeuralCore.h"
#include "DrawTimingCore.h"
#include "TestHarness.h"

#include <future>
#include <thread>

namespace Phantasm::Tests
{
    void RunLiveNeuralCoreTests()
    {
        using namespace LiveNeuralCore;
        using namespace std::chrono_literals;
        const Clock::time_point t{};
        FenceTimeout timeout;
        Check(!timeout.Expired(true, t) && !timeout.Expired(true, t + 1999ms), "live NR: poll across frames");
        Check(timeout.Expired(true, t + 2s), "live NR: two seconds of consecutive busy polls time out");
        Check(!timeout.Expired(false, t + 3s) && !timeout.Expired(true, t + 4s), "live NR: completed slot resets timeout");

        std::mutex view, ngx, queue;
        Timing timing;
        int polls = 0, submits = 0;
        const auto attempt = [&](Fence fence, bool accept = true) {
            timing = {};
            return TryFrame(timing, view, ngx, queue, [&] { ++polls; return fence; },
                            [&] { ++submits; return accept; });
        };
        // Another thread owns the mutex. A blocking regression releases itself after two seconds and fails the check.
        const auto contend = [&](std::mutex& mutex, Blocked reason) {
            std::promise<void> locked, release;
            auto acquired = locked.get_future();
            auto released = release.get_future();
            std::thread worker([&] {
                std::lock_guard guard(mutex);
                locked.set_value();
                released.wait_for(2s);
            });
            acquired.wait();
            const auto result = attempt(Fence::Ready);
            release.set_value();
            worker.join();
            return result == Busy && timing.blocked == reason && submits == 0;
        };
        Check(contend(view, Blocked::View) && polls == 0, "live NR: attachment lock busy before touching the slot");
        Check(contend(ngx, Blocked::Ngx), "live NR: portrait NGX work skips a live evaluation");
        Check(contend(queue, Blocked::Queue), "live NR: busy queue skips before recording");
        Check(attempt(Fence::Busy) == Busy && timing.blocked == Blocked::Fence && submits == 0,
              "live NR: no slot mutation while GPU busy");
        Check(attempt(Fence::Failed) == Failed && submits == 0, "live NR: device error is a failure");
        Check(attempt(Fence::Ready) == Queued && submits == 1 && timing.blocked == Blocked::None,
              "live NR: next free turn submits exactly once");
        Check(attempt(Fence::Ready, false) == Failed && submits == 2, "live NR: refused submission is a failure");

        std::uint64_t value = 0, input = 0, output = 0;
        int waits = 0, evaluations = 0;
        auto frame = [&](int outcome, bool signalOk = true, bool waitOk = true) {
            return Exchange(value, [&](auto v) { input = v; return signalOk; },
                            [&](auto from, auto to) {
                                ++evaluations;
                                return from == input && to == input + 1 ? outcome : -1;
                            },
                            [&](auto v) { ++waits; output = v; return waitOk; });
        };
        Check(frame(Busy) == Busy && frame(Busy) == Busy && value == 2 && waits == 0,
              "live NR: skips keep only input signals and never queue an output wait");
        Check(frame(Queued) == Queued && input == 3 && output == 4 && value == 4 && waits == 1,
              "live NR: resume on the next signal after busy frames");
        Check(frame(Failed) == Failed && value == 5 && waits == 1, "live NR: no wait after failure");
        Check(frame(99) == Failed && value == 6 && waits == 1, "live NR: unknown result cannot promise output");
        Check(frame(Queued, false) == Failed && value == 6 && evaluations == 5, "live NR: failed signal skips evaluation");
        Check(frame(Queued, true, false) == Failed && value == 8 && waits == 2, "live NR: failed wait cannot use output");

        using namespace DrawTimingCore;
        Timer timer{ { 4, 123 }, t };
        timer.Pass(&Passes::shadows, t + 1ms);
        timer.Pass(&Passes::opaque, t + 3ms);
        timer.Pass(&Passes::strands, t + 6ms);
        timer.Enter(&Frame::neural, t + 7ms);
        timer.Enter(&Frame::publish, t + 8ms);
        const auto& f = timer.frame;
        Check(f.parts.shadows == 2 && f.parts.opaque == 3 && f.parts.strands == 1 && f.passes == 6 && f.Total() == 8,
              "draw: pass details sum to the parent without double counting");
        Peak peak;
        peak.Note(f);
        Frame other{ 5, 456 };
        other.neural = 5;
        other.nr.evaluate = 4;
        peak.Note(other);
        for (auto reason : { Blocked::View, Blocked::Settings, Blocked::Fence, Blocked::Ngx, Blocked::Queue }) {
            Frame skipped;
            skipped.nr.Skip(reason);
            peak.Note(skipped);
        }
        Check(peak.drawing.view == 4 && peak.neural.view == 5 && peak.neural.nr.evaluate == 4,
              "draw: neural spike retains its own frame and timing");
        Check(peak.viewBusy == 1 && peak.settingsBusy == 1 && peak.fenceBusy == 1 && peak.ngxBusy == 1 && peak.queueBusy == 1,
              "draw: count each busy reason independently");
        peak = {};
        Check(!peak.ngxBusy && !peak.neural.neural && !peak.drawing.passes, "draw: interval clears counts and peaks");
    }
}
