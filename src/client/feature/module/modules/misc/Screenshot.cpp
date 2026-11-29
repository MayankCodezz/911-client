#include "pch.h"
#include "Screenshot.h"
#include "client/event/events/KeyUpdateEvent.h"
#include "client/event/events/UpdateEvent.h"
#include "client/event/events/RenderOverlayEvent.h"
#include "client/Latite.h"
#include "client/render/Renderer.h"
#include "client/misc/ClientMessageQueue.h"

#include <SHCore.h>
#include <shlwapi.h>
#include <wincodec.h>

#include <winrt/windows.storage.h>
#include <winrt/windows.storage.streams.h>
#include <util/DrawContext.h>
#include <util/DxUtil.h>

using namespace winrt;
using namespace winrt::Windows::Storage::Streams;
using namespace winrt::Windows::Storage;

Screenshot::Screenshot() : Module("Screenshot", L"Screenshot", L"Take a screenshot with a key.", GAME, nokeybind) {
    listen<KeyUpdateEvent>((EventListenerFunc)&Screenshot::onKey);
    listen<UpdateEvent>((EventListenerFunc)&Screenshot::onUpdate);
    listen<RenderOverlayEvent>((EventListenerFunc)&Screenshot::onRenderOverlay, false, 0 /*lowest priority so that Latite renders everything else*/);

    addSetting("ssKey", L"Screenshot key", L"The key you press to take a screenshot", this->screenshotKey);
    setEnabled(true);
}

namespace {
    bool shouldSleep = false;
}

void Screenshot::onKey(Event& evG) {
	auto& ev = reinterpret_cast<KeyUpdateEvent&>(evG);
	if (ev.isDown() && ev.getKey() == std::get<KeyValue>(this->screenshotKey)) {
		// take a screenshot
        queueToScreenshot = true;
        screenshotPath = util::GetLatitePath() / "Screenshots";
        std::error_code ec; std::filesystem::create_directories(screenshotPath, ec);
        //shouldSleep = true;
	}
}

void Screenshot::onRenderOverlay(Event& ev) {
    D2DUtil dc;
    if (queueToScreenshot) {
        queueToScreenshot = false;
        std::filesystem::path outFile;
        if (takeScreenshot(screenshotPath, outFile)) {
            Latite::getClientMessageQueue().push(std::format("Screenshot saved to {}", outFile.string()));
        }
        else {
            Latite::getClientMessageQueue().push("Screenshot failed");
        }
    }

    if (savedBitmap) {
        auto now = std::chrono::system_clock::now();
        auto dist = now - startTime;
        if (std::chrono::duration_cast<std::chrono::milliseconds>(dist).count() > 4000ll /*4 seconds*/) {
            this->savedBitmap = std::nullopt;
            this->lerpX = 0.f;
            this->lerpY = 0.f;
            this->flashLerp = 0.f;
            return;
        }
        if (flashLerp > 0.f) {
            // fade out
            flashLerp -= 0.05f * Latite::getRenderer().getDeltaTime();
            auto ss = Latite::getRenderer().getScreenSize();
            dc.fillRectangle({ 0.f, 0.f, ss.width, ss.height }, { 1.f, 1.f, 1.f, flashLerp });
        }
    }
}

void Screenshot::onUpdate(Event& ev) {
    if (shouldSleep) {
        Sleep(200);
        shouldSleep = false;
    }
}

bool Screenshot::takeScreenshot(std::filesystem::path const& dir, std::filesystem::path& outFile) {
    try {
        // timestamped file name so earlier screenshots are never overwritten
        auto now = std::chrono::system_clock::now();
        std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm tmv{};
        localtime_s(&tmv, &t);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
        wchar_t name[64];
        swprintf_s(name, L"911_%04d-%02d-%02d_%02d-%02d-%02d-%03d.png", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec, (int)ms);
        outFile = dir / name;

        ComPtr<ID2D1Bitmap1> bmp;
        bmp.Attach(Latite::getRenderer().copyCurrentBitmap()); // returns an owned reference
        if (!bmp) return false;

        auto ctx = Latite::getRenderer().getDeviceContext();
        ctx->Flush();

        ComPtr<IStream> stream;
        ThrowIfFailed(SHCreateStreamOnFileEx(outFile.c_str(), STGM_CREATE | STGM_WRITE | STGM_SHARE_EXCLUSIVE, FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &stream));

        auto wicFactory = Latite::getRenderer().getImagingFactory();
        // https://learn.microsoft.com/en-us/windows/win32/direct2d/save-direct2d-content-to-an-image-file
        ComPtr<IWICBitmapEncoder> wicBitmapEncoder;
        ThrowIfFailed(wicFactory->CreateEncoder(GUID_ContainerFormatPng, nullptr, wicBitmapEncoder.GetAddressOf()));
        ThrowIfFailed(wicBitmapEncoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
        ComPtr<IWICBitmapFrameEncode> wicFrameEncode;
        ThrowIfFailed(wicBitmapEncoder->CreateNewFrame(&wicFrameEncode, nullptr));
        ThrowIfFailed(wicFrameEncode->Initialize(nullptr));
        ComPtr<IWICImageEncoder> imageEncoder;
        ThrowIfFailed(wicFactory->CreateImageEncoder(Latite::getRenderer().getDevice(), &imageEncoder));
        ThrowIfFailed(imageEncoder->WriteFrame(bmp.Get(), wicFrameEncode.Get(), nullptr));
        ThrowIfFailed(wicFrameEncode->Commit());
        ThrowIfFailed(wicBitmapEncoder->Commit());
        ThrowIfFailed(stream->Commit(STGC_DEFAULT));
        return true;
    }
    catch (...) {
        return false;
    }
}
