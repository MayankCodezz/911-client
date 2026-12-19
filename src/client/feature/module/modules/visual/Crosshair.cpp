#include "pch.h"
#include "Crosshair.h"
#include "client/Latite.h"
#include "client/render/Renderer.h"
#include "client/screen/ScreenManager.h"
#include "client/event/events/RenderLayerEvent.h"
#include "client/event/events/RenderOverlayEvent.h"
#include "mc/common/client/gui/controls/UIControl.h"
#include "mc/common/client/gui/controls/VisualTree.h"

namespace {
	enum Style {
		CrossGap, CrossSolid, Dot, Circle, CircleDot, TShape, XShape, Square, CrossDot, Diamond, Chevron, Brackets, CrossCircle, Triangle, Star, FourDots, Arrow, Hexagon, DoubleRing, SquareDot, ThreeDots, CornerPlus, StyleCount
	};

	void drawShape(ID2D1DeviceContext* ctx, ID2D1SolidColorBrush* br, int style, float cx, float cy, float s, float g, float t) {
		auto line = [&](float x1, float y1, float x2, float y2) {
			ctx->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), br, t);
		};
		auto dot = [&](float r) {
			ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), br);
		};
		auto ring = [&](float r) {
			ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), br, t);
		};
		auto cross = [&](float gg, bool up, bool down, bool left, bool right) {
			if (up) line(cx, cy - gg, cx, cy - gg - s);
			if (down) line(cx, cy + gg, cx, cy + gg + s);
			if (left) line(cx - gg, cy, cx - gg - s, cy);
			if (right) line(cx + gg, cy, cx + gg + s, cy);
		};

		switch (style) {
		case CrossGap: cross(g, true, true, true, true); break;
		case CrossSolid: cross(0.f, true, true, true, true); break;
		case Dot: dot(t * 1.5f); break;
		case Circle: ring(s); break;
		case CircleDot: ring(s); dot(t * 1.5f); break;
		case TShape: cross(g, false, true, true, true); break;
		case XShape: {
			float d = 0.70710678f;
			line(cx + g * d, cy + g * d, cx + (g + s) * d, cy + (g + s) * d);
			line(cx - g * d, cy + g * d, cx - (g + s) * d, cy + (g + s) * d);
			line(cx + g * d, cy - g * d, cx + (g + s) * d, cy - (g + s) * d);
			line(cx - g * d, cy - g * d, cx - (g + s) * d, cy - (g + s) * d);
			break;
		}
		case Square:
			ctx->DrawRectangle(D2D1::RectF(cx - s, cy - s, cx + s, cy + s), br, t);
			break;
		case CrossDot: cross(g, true, true, true, true); dot(t * 1.2f); break;
		case Diamond:
			line(cx, cy - s, cx + s, cy); line(cx + s, cy, cx, cy + s);
			line(cx, cy + s, cx - s, cy); line(cx - s, cy, cx, cy - s);
			break;
		case Chevron:
			line(cx - s, cy + s * 0.5f, cx, cy - s * 0.5f);
			line(cx, cy - s * 0.5f, cx + s, cy + s * 0.5f);
			break;
		case Brackets: {
			float l = s * 0.5f;
			line(cx - s, cy - s, cx - s + l, cy - s); line(cx - s, cy - s, cx - s, cy - s + l);
			line(cx + s, cy - s, cx + s - l, cy - s); line(cx + s, cy - s, cx + s, cy - s + l);
			line(cx - s, cy + s, cx - s + l, cy + s); line(cx - s, cy + s, cx - s, cy + s - l);
			line(cx + s, cy + s, cx + s - l, cy + s); line(cx + s, cy + s, cx + s, cy + s - l);
			break;
		}
		case CrossCircle: cross(g + s * 0.6f, true, true, true, true); ring(g + s * 0.3f); break;
		case Triangle:
			line(cx, cy - s, cx + s, cy + s * 0.8f); line(cx + s, cy + s * 0.8f, cx - s, cy + s * 0.8f);
			line(cx - s, cy + s * 0.8f, cx, cy - s);
			break;
		case Star: {
			cross(g, true, true, true, true);
			float d = 0.70710678f, a = g * d, b = (g + s * 0.7f) * d;
			line(cx + a, cy + a, cx + b, cy + b); line(cx - a, cy + a, cx - b, cy + b);
			line(cx + a, cy - a, cx + b, cy - b); line(cx - a, cy - a, cx - b, cy - b);
			break;
		}
		case Arrow:
			line(cx, cy + s, cx, cy - s);
			line(cx, cy - s, cx - s * 0.6f, cy - s * 0.4f);
			line(cx, cy - s, cx + s * 0.6f, cy - s * 0.4f);
			break;
		case Hexagon: {
			float hh = s * 0.5f, qq = s * 0.8660254f;
			line(cx, cy - s, cx + qq, cy - hh);
			line(cx + qq, cy - hh, cx + qq, cy + hh);
			line(cx + qq, cy + hh, cx, cy + s);
			line(cx, cy + s, cx - qq, cy + hh);
			line(cx - qq, cy + hh, cx - qq, cy - hh);
			line(cx - qq, cy - hh, cx, cy - s);
			break;
		}
		case DoubleRing:
			ring(s);
			ring(s * 0.55f);
			break;
		case SquareDot:
			ctx->DrawRectangle(D2D1::RectF(cx - s, cy - s, cx + s, cy + s), br, t);
			dot(t * 1.4f);
			break;
		case ThreeDots:
			ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy - g - s * 0.5f), t, t), br);
			ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), t, t), br);
			ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy + g + s * 0.5f), t, t), br);
			break;
		case CornerPlus:
			cross(g, true, true, true, true);
			line(cx - s, cy - s, cx - s * 0.6f, cy - s);
			line(cx - s, cy - s, cx - s, cy - s * 0.6f);
			line(cx + s, cy - s, cx + s * 0.6f, cy - s);
			line(cx + s, cy - s, cx + s, cy - s * 0.6f);
			line(cx - s, cy + s, cx - s * 0.6f, cy + s);
			line(cx - s, cy + s, cx - s, cy + s * 0.6f);
			line(cx + s, cy + s, cx + s * 0.6f, cy + s);
			line(cx + s, cy + s, cx + s, cy + s * 0.6f);
			break;
		case FourDots: {
			float o = g + s * 0.5f;
			ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - o, cy), t, t), br);
			ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + o, cy), t, t), br);
			ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy - o), t, t), br);
			ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy + o), t, t), br);
			break;
		}
		}
	}
}

Crosshair::Crosshair()
    : Module("Crosshair", L"Custom Crosshair", L"Draws a custom crosshair at the screen center.", HUD, nokeybind) {
    const wchar_t* names[] = { L"Cross (gap)", L"Cross (solid)", L"Dot", L"Circle", L"Circle + dot", L"T shape", L"X shape",
        L"Square", L"Cross + dot", L"Diamond", L"Chevron", L"Corner brackets", L"Cross + circle", L"Triangle", L"Star", L"Four dots", L"Arrow", L"Hexagon", L"Double ring", L"Square + dot", L"Three dots", L"Corner plus" };
    for (int i = 0; i < StyleCount; i++) styleData.addEntry(EnumEntry { i, std::wstring(names[i]) });

    addEnumSetting("style", L"Style", L"Crosshair shape", styleData);
    addSliderSetting("size", L"Size", L"", size, FloatValue(1.f), FloatValue(40.f), FloatValue(0.5f));
    addSliderSetting("thickness", L"Thickness", L"", thickness, FloatValue(1.f), FloatValue(8.f), FloatValue(0.5f));
    addSliderSetting("gap", L"Gap", L"Gap in the middle (styles with a gap)", gap, FloatValue(0.f), FloatValue(20.f),
                     FloatValue(1.f));
    addSetting("color", L"Color", L"", color);
    addSetting("outline", L"Outline", L"Dark outline for visibility", outline);

    listen<RenderLayerEvent>(&Crosshair::onRenderLayer, true, 10);
    listen<RenderOverlayEvent>(&Crosshair::onRenderOverlay, true, 50);
}

void Crosshair::onRenderLayer(Event& evG) {
    auto& ev = reinterpret_cast<RenderLayerEvent&>(evG);
    // Only true while the HUD (no menu or inventory screen) is the screen being built this frame.
    if (ev.getScreenView()->visualTree->rootControl->name == "hud_screen") {
        onHudThisFrame = true;
    }
}

void Crosshair::onRenderOverlay(Event& evG) {
    bool hud = onHudThisFrame;
    onHudThisFrame = false;
    if (!isEnabled() || !hud) return;
    if (!SDK::ClientInstance::get()->getLocalPlayer()) return;
    if (Latite::getScreenManager().getActiveScreen().has_value()) return;

    auto& ev = reinterpret_cast<RenderOverlayEvent&>(evG);
    ID2D1DeviceContext* ctx = ev.getDeviceContext();
    Renderer* renderer = &Latite::getRenderer();
    D2D1_SIZE_F ss = renderer->getScreenSize();
    ID2D1SolidColorBrush* br = renderer->getSolidBrush();
    if (!br) return;

    int style = std::clamp(std::get<EnumValue>(*styleData.getValue()).val, 0, (int)StyleCount - 1);
    float s = std::get<FloatValue>(size), g = std::get<FloatValue>(gap), t = std::get<FloatValue>(thickness);
    auto col = std::get<ColorValue>(color).getMainColor();
    float cx = ss.width * 0.5f, cy = ss.height * 0.5f;

    if (std::get<BoolValue>(outline)) {
        br->SetColor(D2D1::ColorF(0.f, 0.f, 0.f, col.a));
        drawShape(ctx, br, style, cx, cy, s, g, t + 2.f);
    }
    br->SetColor(D2D1::ColorF(col.r, col.g, col.b, col.a));
    drawShape(ctx, br, style, cx, cy, s, g, t);
}
