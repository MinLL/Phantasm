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

        // The renderer's source is always a single-sample RGBA8 texture with one slice and one mip. The spare's own
        // GetDevice is not compared with the device: a wrapper can answer another pointer for the same device, and
        // the renderer drops the spare itself when the engine's device changes.
        ComPtr<ID3D11Texture2D> Take(ID3D11Device*, const D3D11_TEXTURE2D_DESC& desc)
        {
            if (!spare) return {};
            D3D11_TEXTURE2D_DESC have{};
            spare->GetDesc(&have);
            if (have.Width != desc.Width || have.Height != desc.Height || have.Format != desc.Format) {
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

        // Why the last Start or Poll failed (a short phrase; nullptr when that call did not fail) and the D3D result
        // behind it.
        const char* Failure() const { return failure; }
        HRESULT     FailureCode() const { return failureCode; }
        // The no-wait read this copy tried first was refused, not merely busy (failure code), and the waiting read
        // that followed succeeded.
        bool        Waited() const { return waited; }
        HRESULT     NoWaitCode() const { return noWaitCode; }

        bool Start(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* source,
                   Cache& cache, DrawTimingCore::Frame& timing)
        {
            failure = nullptr;
            failureCode = S_OK;
            if (!source) return Fail("no source image", S_OK);
            if (Pending()) return Fail("a copy is already pending", S_OK);
            waited = false;
            noWaitCode = S_OK;
            D3D11_TEXTURE2D_DESC td{};
            source->GetDesc(&td);
            width = timing.width = td.Width;
            height = timing.height = td.Height;
            if (td.Format != DXGI_FORMAT_R8G8B8A8_TYPELESS || td.SampleDesc.Count != 1 ||
                td.ArraySize != 1 || td.MipLevels != 1) return Fail("the source is not single-sample RGBA8", S_OK);
            td.Usage = D3D11_USAGE_STAGING;
            td.BindFlags = td.MiscFlags = 0;
            td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            queued = Clock::now();
            texture = cache.Take(device, td);
            reused = timing.reused = Pending();
            if (!texture) {
                const auto made = device->CreateTexture2D(&td, nullptr, &texture);
                if (FAILED(made)) return Fail("the staging texture was refused", made);
            }
            const auto beforeCopy = Clock::now();
            timing.create = Ms(queued, beforeCopy);
            context->CopyResource(texture.Get(), source);
            timing.copy = Ms(beforeCopy, Clock::now());
            polls = 0;
            mapTotal = 0;
            return true;
        }

        // Poll on a later carrier turn even if the image is otherwise up to date. Never spins or flushes, except
        // when the no-wait read is refused outright (some D3D11 wrappers do): then one waiting read, as before
        // reads were deferred. The texture's own GetDevice is never compared with `device`: a wrapper can answer
        // another pointer for the same device, and the copy was made on the engine's one device.
        Result Poll(ID3D11Device*, ID3D11DeviceContext* context, Cache& cache,
                    std::vector<std::uint8_t>& rgba, DrawTimingCore::Frame& timing)
        {
            if (!texture) {
                Fail("no copy is pending", S_OK);
                return Result::Failed;
            }
            failure = nullptr;
            failureCode = S_OK;
            timing.width = width;
            timing.height = height;
            timing.reused = reused;
            timing.polls = ++polls;
            D3D11_MAPPED_SUBRESOURCE map{};
            const auto before = Clock::now();
            auto hr = context->Map(texture.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &map);
            if (hr != DXGI_ERROR_WAS_STILL_DRAWING && FAILED(hr)) {
                noWaitCode = hr;
                hr = context->Map(texture.Get(), 0, D3D11_MAP_READ, 0, &map);
                waited = SUCCEEDED(hr);
            }
            const auto after = Clock::now();
            timing.map = Ms(before, after);
            mapTotal += timing.map;
            timing.mapTotal = mapTotal;
            timing.latency = Ms(queued, after);
            if (hr == DXGI_ERROR_WAS_STILL_DRAWING) return Result::Waiting;
            if (FAILED(hr)) {
                texture.Reset();
                Fail("the image could not be read", hr);
                return Result::Failed;
            }
            const auto row = static_cast<std::size_t>(width) * 4;
            try {
                rgba.resize(row * height);
            } catch (...) {
                context->Unmap(texture.Get(), 0);
                texture.Reset();
                Fail("no memory for the pixels", E_OUTOFMEMORY);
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

        bool Fail(const char* why, HRESULT code)
        {
            failure = why;
            failureCode = code;
            return false;
        }

        ComPtr<ID3D11Texture2D> texture;
        Clock::time_point queued{};
        std::uint32_t width = 0, height = 0, polls = 0;
        double mapTotal = 0;
        bool reused = false;
        const char* failure = nullptr;
        HRESULT failureCode = S_OK;
        bool waited = false;
        HRESULT noWaitCode = S_OK;
    };
}
