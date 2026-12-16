#pragma once

// Carrier thread under LiveLock. A copy belongs to one shot (or one live view's batch).
// Cancellation drops the pending staging texture. Only a completed, unmapped copy returns to the cache.

#include "DrawTimingCore.h"

#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace Phantasm::StillReadback
{
    using Microsoft::WRL::ComPtr;
    using DrawTimingCore::Clock;

    enum class Result { Waiting, Ready, Failed };

    struct Cache
    {
        ComPtr<ID3D11Texture2D> spare;

        // The renderer's source is always a single-sample RGBA8 texture with one slice and one mip.
        ComPtr<ID3D11Texture2D> Take(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& desc)
        {
            if (!spare) return {};
            ComPtr<ID3D11Device> owner;
            spare->GetDevice(&owner);
            D3D11_TEXTURE2D_DESC have{};
            spare->GetDesc(&have);
            if (owner.Get() != device || have.Width != desc.Width || have.Height != desc.Height ||
                have.Format != desc.Format) {
                spare.Reset();
                return {};
            }
            return std::move(spare);
        }
    };

    class Copy
    {
    public:
        Copy() = default;
        Copy(Copy&&) = default;
        Copy& operator=(Copy&&) = default;
        Copy(const Copy&) = delete;
        Copy& operator=(const Copy&) = delete;

        bool Pending() const { return texture != nullptr; }

        bool Start(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* source,
                   Cache& cache, DrawTimingCore::Frame& timing)
        {
            if (!source || Pending()) return false;
            D3D11_TEXTURE2D_DESC td{};
            source->GetDesc(&td);
            if (td.Format != DXGI_FORMAT_R8G8B8A8_TYPELESS || td.SampleDesc.Count != 1 ||
                td.ArraySize != 1 || td.MipLevels != 1) return false;
            width = timing.width = td.Width;
            height = timing.height = td.Height;
            td.Usage = D3D11_USAGE_STAGING;
            td.BindFlags = td.MiscFlags = 0;
            td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            queued = Clock::now();
            texture = cache.Take(device, td);
            reused = timing.reused = Pending();
            if (!texture && FAILED(device->CreateTexture2D(&td, nullptr, &texture))) return false;
            const auto beforeCopy = Clock::now();
            timing.create = Ms(queued, beforeCopy);
            context->CopyResource(texture.Get(), source);
            timing.copy = Ms(beforeCopy, Clock::now());
            polls = 0;
            mapTotal = 0;
            return true;
        }

        // Poll on a later carrier turn even if the image is otherwise up to date. Never spin or flush.
        Result Poll(ID3D11Device* device, ID3D11DeviceContext* context, Cache& cache,
                    std::vector<std::uint8_t>& rgba, DrawTimingCore::Frame& timing)
        {
            if (!texture) return Result::Failed;
            ComPtr<ID3D11Device> owner;
            texture->GetDevice(&owner);
            if (owner.Get() != device) {
                texture.Reset();
                return Result::Failed;
            }
            timing.width = width;
            timing.height = height;
            timing.reused = reused;
            timing.polls = ++polls;
            D3D11_MAPPED_SUBRESOURCE map{};
            const auto before = Clock::now();
            const auto hr = context->Map(texture.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &map);
            const auto after = Clock::now();
            timing.map = Ms(before, after);
            mapTotal += timing.map;
            timing.mapTotal = mapTotal;
            timing.latency = Ms(queued, after);
            if (hr == DXGI_ERROR_WAS_STILL_DRAWING) return Result::Waiting;
            if (FAILED(hr)) {
                texture.Reset();
                return Result::Failed;
            }
            const auto row = static_cast<std::size_t>(width) * 4;
            try {
                rgba.resize(row * height);
            } catch (...) {
                context->Unmap(texture.Get(), 0);
                texture.Reset();
                return Result::Failed;
            }
            for (UINT y = 0; y < height; ++y) {
                std::memcpy(rgba.data() + row * y,
                            static_cast<const std::uint8_t*>(map.pData) + std::size_t(map.RowPitch) * y, row);
            }
            context->Unmap(texture.Get(), 0);
            cache.spare = std::move(texture);
            timing.rows = Ms(after, Clock::now());
            return Result::Ready;
        }

    private:
        static double Ms(Clock::time_point start, Clock::time_point end)
        {
            return std::chrono::duration<double, std::milli>(end - start).count();
        }

        ComPtr<ID3D11Texture2D> texture;
        Clock::time_point queued{};
        std::uint32_t width = 0, height = 0, polls = 0;
        double mapTotal = 0;
        bool reused = false;
    };
}
