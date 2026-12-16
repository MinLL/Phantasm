#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>

namespace Phantasm::LiveNeuralCore
{
    using Clock = std::chrono::steady_clock;
    enum Result : int { Failed, Queued, Busy };
    enum class Fence { Ready, Busy, Failed };
    enum class Blocked : std::uint32_t { None, View, Settings, Fence, Ngx, Queue };

    // Per draw, including attempts that never reach the driver. Durations are CPU milliseconds.
    struct Timing
    {
        Blocked blocked = Blocked::None;
        double attach = 0, prepare = 0, flush = 0, locks = 0, fence = 0, evaluate = 0, submit = 0, output = 0;

        Result Skip(Blocked reason)
        {
            blocked = reason;
            return Busy;
        }
    };

    inline double Since(Clock::time_point t)
    {
        return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
    }

    // Keep the two-second failure limit across polls of the same ring slot, without parking the render thread.
    struct FenceTimeout
    {
        Clock::time_point first{};
        bool pending = false;

        bool Expired(bool busy, Clock::time_point now)
        {
            if (busy && !pending) first = now;
            pending = busy;
            return busy && now - first >= std::chrono::seconds(2);
        }
    };

    // The D3D input signal is real even if Vulkan skips this frame. Never wait for the unpromised
    // output value in that case. The next D3D input can use it instead.
    template <class Signal, class Evaluate, class Wait>
    Result Exchange(std::uint64_t& value, Signal signal, Evaluate evaluate, Wait wait)
    {
        if (!signal(value + 1)) return Failed;
        ++value;
        const int result = evaluate(value, value + 1);
        if (result == Busy) return Busy;
        if (result != Queued) return Failed;
        ++value;
        return wait(value) ? Queued : Failed;
    }

    // Acquire both worker-shared locks before recording anything. A skipped frame must leave the NGX
    // history, command buffer, fence and slot index untouched. Only a queued submission owns the output.
    template <class Poll, class Submit>
    Result TryFrame(Timing& timing, std::mutex& view, std::mutex& ngx, std::mutex& queue, Poll poll, Submit submit)
    {
        auto t = Clock::now();
        std::unique_lock live(view, std::try_to_lock);
        timing.locks = Since(t);
        if (!live) return timing.Skip(Blocked::View);
        t = Clock::now();
        const auto ready = poll();
        timing.fence = Since(t);
        if (ready == Fence::Busy) return timing.Skip(Blocked::Fence);
        if (ready == Fence::Failed) return Failed;

        t = Clock::now();
        std::unique_lock feature(ngx, std::try_to_lock);
        if (!feature) {
            timing.locks += Since(t);
            return timing.Skip(Blocked::Ngx);
        }
        std::unique_lock submission(queue, std::try_to_lock);
        timing.locks += Since(t);
        if (!submission) return timing.Skip(Blocked::Queue);
        return submit() ? Queued : Failed;
    }
}
