#include "pch.h"
#include "ReachDisplay.h"
#include <mc/common/world/level/HitResult.h>

ReachDisplay::ReachDisplay()
    : TextModule("ReachDisplay", LocalizeString::get("client.textmodule.reachDisplay.name"),
                 LocalizeString::get("client.textmodule.reachDisplay.desc"), HUD) {
	listen<ClickEvent>((EventListenerFunc)&ReachDisplay::onAttack);

    std::get<TextValue>(this->prefix) = std::wstring(L"Reach: ");
    std::get<TextValue>(this->suffix) = std::wstring(L" blocks");

    addSliderSetting("decimals", LocalizeString::get("client.textmodule.reachDisplay.decimals.name"),
                     LocalizeString::get("client.textmodule.reachDisplay.decimals.desc"), this->decimals,
                     FloatValue(0.f), FloatValue(6.f), FloatValue(1.f));
}

std::wstringstream ReachDisplay::text(bool isDefault, bool inEditor) {
    if (std::chrono::system_clock::now() - lastAttack > 3s) {
        reach = 0.0f;
    }

    return (std::wstringstream() << std::fixed << std::setprecision((size_t)(std::get<FloatValue>(decimals)))) << reach;
}

namespace {
	// Reads the entity hit distance at the moment of a left click. Guarded: any access error
	// or implausible value is ignored and the display is left unchanged.
	bool readEntityReach(float& out) {
		__try {
			auto ci = SDK::ClientInstance::get();
			if (!ci || !ci->minecraft) return false;
			auto level = ci->minecraft->getLevel();
			if (!level) return false;
			auto hr = level->getHitResult();
			if (!hr) return false;
			if (hr->hitType != SDK::HitType::ENTITY) return false;
			float dx = hr->hitPos.x - hr->start.x;
			float dy = hr->hitPos.y - hr->start.y;
			float dz = hr->hitPos.z - hr->start.z;
			float d = sqrtf(dx * dx + dy * dy + dz * dz);
			if (!(d > 0.05f && d < 12.f)) return false;
			out = d;
			return true;
		}
		__except (EXCEPTION_EXECUTE_HANDLER) {
			return false;
		}
	}
}

void ReachDisplay::onAttack(Event& evG) {
	auto& ev = reinterpret_cast<ClickEvent&>(evG);
	// Read-only: left button pressed only. Never cancels or alters the click.
	if (ev.getMouseButton() != 1 || !ev.isDown()) return;
	float d = 0.f;
	if (readEntityReach(d)) {
		reach = d;
		lastAttack = std::chrono::system_clock::now();
	}
}
