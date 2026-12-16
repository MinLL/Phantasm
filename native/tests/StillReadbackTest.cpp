// A real D3D11 software device exercises the renderer readback path without starting Skyrim.

#include "TestHarness.h"
#include "../src/StillReadback.h"

#include <chrono>
#include <thread>

namespace Phantasm::Tests
{
    void RunStillReadbackTests()
    {
        using namespace StillReadback;
        using namespace std::chrono_literals;

        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        const auto hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                                          &device, nullptr, &context);
        Check(SUCCEEDED(hr), "readback: WARP device");
        if (FAILED(hr)) return;

        Cache cache;
        auto capture = [&](UINT w, UINT h, bool reuse, bool cancel) {
            D3D11_TEXTURE2D_DESC td{};
            td.Width = w;
            td.Height = h;
            td.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
            td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
            td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            std::vector<std::uint8_t> pixels(std::size_t(w) * h * 4);
            for (std::size_t i = 0; i < pixels.size(); ++i) pixels[i] = static_cast<std::uint8_t>(i * 13 + i / w);
            D3D11_SUBRESOURCE_DATA initial{ pixels.data(), w * 4, 0 };
            ComPtr<ID3D11Texture2D> source;
            const auto made = device->CreateTexture2D(&td, &initial, &source);
            Check(SUCCEEDED(made), "readback: create RGBA8 source");
            if (FAILED(made)) return;
            Copy copy;
            DrawTimingCore::Frame timing;
            const bool started = copy.Start(device.Get(), context.Get(), source.Get(), cache, timing);
            Check(started && copy.Pending() && !cache.spare && timing.polls == 0, "readback: submit without mapping");
            if (!started) return;
            Check(timing.reused == reuse, "readback: reuse only compatible completed textures");
            Check(!copy.Start(device.Get(), context.Get(), source.Get(), cache, timing), "readback: never overwrite a pending copy");
            if (cancel) {
                copy = {};
                Check(!copy.Pending() && !cache.spare, "readback: drop a cancelled copy without recycling it");
                return;
            }
            // A real view can redraw and release its target while the copy is pending.
            std::vector<std::uint8_t> changed(pixels.size(), 0);
            context->UpdateSubresource(source.Get(), 0, nullptr, changed.data(), w * 4, 0);
            source.Reset();
            context->Flush();   // The standalone test has no Present.
            const auto stop = Clock::now() + 3s;
            std::vector<std::uint8_t> out;
            Result result;
            double mapSum = 0;
            do {
                timing = {};
                result = copy.Poll(device.Get(), context.Get(), cache, out, timing);
                mapSum += timing.map;
                if (result == Result::Waiting) std::this_thread::sleep_for(1ms);
            } while (result == Result::Waiting && Clock::now() < stop);
            Check(result == Result::Ready && cache.spare && !copy.Pending(), "readback: return texture only after unmap");
            Check(timing.mapTotal == mapSum, "readback: count time spent on all map attempts");
            Check(out == pixels, "readback: preserve every byte of the original frame including padded rows");
            Check(timing.width == w && timing.height == h && timing.polls && timing.reused == reuse,
                  "readback: report original dimensions, polls and reuse");
            Check(copy.Poll(device.Get(), context.Get(), cache, out, timing) == Result::Failed,
                  "readback: no second completion");
        };
        capture(73, 39, false, false);
        capture(73, 39, true, false);
        capture(87, 39, false, true);
        capture(87, 39, false, false);
        capture(1536, 1536, false, false);
        capture(1536, 1536, true, false);
    }
}
