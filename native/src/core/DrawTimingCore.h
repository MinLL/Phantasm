#pragma once

#include "LiveNeuralCore.h"

#include <chrono>
#include <cstdint>

namespace Phantasm::DrawTimingCore
{
    using Clock = std::chrono::steady_clock;

    struct Passes
    {
        double shadows = 0, opaque = 0, detail = 0, strands = 0, blend = 0, effects = 0;
    };

    // Elapsed CPU time inside one carrier draw, including waits. Readback is nested in stills.
    struct Frame
    {
        std::uint32_t view = 0, form = 0, width = 0, height = 0;
        double setup = 0, passes = 0, stills = 0, neural = 0, publish = 0;
        double create = 0, copy = 0, map = 0, rows = 0;
        double mapTotal = 0;  // all polls of this copy. Only map is part of this turn.
        double latency = 0;   // elapsed since submission, including intervening frames. Excluded from CPU costs.
        unsigned polls = 0;
        bool reused = false;

        Passes parts;
        LiveNeuralCore::Timing nr;

        double Total() const { return setup + passes + stills + neural + publish; }
        double Readback() const { return create + copy + map + rows; }
    };

    struct Timer
    {
        Frame frame;
        Clock::time_point last = Clock::now();
        double Frame::*stage = &Frame::setup;
        double Passes::*part = nullptr;

        void Enter(double Frame::*next, Clock::time_point now = Clock::now())
        {
            const double elapsed = std::chrono::duration<double, std::milli>(now - last).count();
            frame.*stage += elapsed;
            if (part) frame.parts.*part += elapsed;
            part = nullptr;
            last = now;
            stage = next;
        }

        void Pass(double Passes::*next, Clock::time_point now = Clock::now())
        {
            Enter(&Frame::passes, now);
            part = next;
        }
    };

    struct Peak
    {
        Frame worst{}, readback{}, drawing{}, neural{};
        unsigned viewBusy = 0, settingsBusy = 0, fenceBusy = 0, ngxBusy = 0, queueBusy = 0;

        void Note(const Frame& f)
        {
            using LiveNeuralCore::Blocked;
            switch (f.nr.blocked) {
            case Blocked::None: break;
            case Blocked::View: ++viewBusy; break;
            case Blocked::Settings: ++settingsBusy; break;
            case Blocked::Fence: ++fenceBusy; break;
            case Blocked::Ngx: ++ngxBusy; break;
            case Blocked::Queue: ++queueBusy; break;
            }
            if (f.passes > drawing.passes) drawing = f;
            if (f.neural > neural.neural) neural = f;
            if (f.Total() > worst.Total()) worst = f;
            if (f.Readback() > readback.Readback()) readback = f;
        }
    };
}
