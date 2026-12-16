#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <utility>

namespace Phantasm::StillCompletionCore
{
    // Game thread only. The renderer slot can be reused while the worker still owns the pixels.
    // Only the first taker gets the answer. Remove it before calling the client, which can reenter.
    template <class Answer>
    class Pending
    {
    public:
        void Start(std::uint32_t id, std::uint32_t client, Answer answer)
        {
            entries.emplace(id, Entry{ client, std::move(answer) });
        }

        bool Contains(std::uint32_t id) const { return entries.contains(id); }

        // The renderer serializes captures, so checking capacity before an actor starts reserves its turn.
        // Cancelled jobs occupy a slot until the worker has dropped the pixels and the delivery task has run.
        static constexpr std::size_t kMaxNeural = 3;

        bool Full() const { return neural.size() >= kMaxNeural; }

        std::weak_ptr<void> BeginNeural(std::uint32_t id)
        {
            const auto it = entries.find(id);
            if (it == entries.end() || Full() || neural.contains(id)) return {};
            it->second.lifetime = std::make_shared<char>();
            neural.insert(id);
            return it->second.lifetime;
        }

        Answer FinishNeural(std::uint32_t id)
        {
            if (!neural.erase(id)) return {};
            return Take(id);
        }

        Answer Take(std::uint32_t id)
        {
            auto node = entries.extract(id);
            return node.empty() ? Answer{} : std::move(node.mapped().answer);
        }

        Answer Cancel(std::uint32_t id, std::uint32_t client)
        {
            const auto it = entries.find(id);
            if (it == entries.end() || it->second.client != client) return {};
            return Take(id);
        }

        void Release(std::uint32_t client)
        {
            std::erase_if(entries, [client](const auto& p) { return p.second.client == client; });
        }

        template <class CancelFn>
        void CancelAll(CancelFn cancel)
        {
            auto old = std::exchange(entries, {});
            for (auto& [id, entry] : old) cancel(entry.answer);
        }

    private:
        struct Entry
        {
            std::uint32_t client;
            Answer        answer;
            std::shared_ptr<void> lifetime{};
        };
        std::map<std::uint32_t, Entry> entries;
        std::set<std::uint32_t> neural;
    };
}
