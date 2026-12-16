#pragma once

namespace Phantasm::StillFenceCore
{
    enum class Result { Ok, Failed, DeviceLost };

    // Resetting the fence does not schedule a signal. Only an accepted submission needs a wait.
    // A failed wait, unlike a failed submit, can leave the GPU using the command buffer and images.
    class Fence
    {
    public:
        bool Ready() const { return !pending && !lost; }
        bool Pending() const { return pending; }

        template <class Submit, class Wait>
        bool Run(Submit submit, Wait wait)
        {
            if (!Ready()) return false;
            const auto result = submit();
            lost = result == Result::DeviceLost;
            pending = result == Result::Ok;
            return pending && Finish(wait);
        }

        template <class Wait>
        bool Finish(Wait wait)
        {
            if (!pending) return !lost;
            const auto result = wait();
            lost = result == Result::DeviceLost;
            pending = result == Result::Failed;
            return Ready();
        }

    private:
        bool pending = false;
        bool lost = false;
    };
}
