#include <Scripts/UI/HealthDisplay.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <Delusive/Runtime/UI/UIScriptContainer.h>
#include <Delusive/Runtime/UI/UICanvas.h>
#include <Delusive/Runtime/Agents/PlayerAgent.h>
#include <Delusive/Internal/Rendering/DelusiveRenderer.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Runtime/Talismans/Talisman.h>

HealthDisplay::HealthDisplay()
	: UIScript() {
	scriptName = "HealthDisplay";
	RegisterProperties();
}

void HealthDisplay::RegisterProperties() {
	UIScript::RegisterProperties();

	registry->Register("spacing", &spacing);
	registry->Register("anchorTopLeft", &anchorTopLeft);
	registry->Register("leftOffset", &leftOffset);
	registry->Register("topOffset", &topOffset);
	registry->Register("iconSize", &style.iconSize);
	registry->Register("stringSize", &style.stringSize);
	registry->Register("stringSpacing", &style.stringSpacing);
	registry->Register("stringXOffset", &style.stringXOffset);
	registry->Register("stringYOffset", &style.stringYOffset);
}

void HealthDisplay::RelocateReferences() {
	UIScript::RelocateReferences();
	player = nullptr;
	builtFrom.clear();
}

void HealthDisplay::OnUpdate(float) {
	if (!rootElement || !rootElement->GetEnabled()) return;

	UICanvas* canvas = rootElement->GetCanvas();
	//Looked up every frame: the canvas is shared, so the player changes between the builder and play
	player = canvas ? canvas->FetchPlayer() : nullptr;
	if (!player) return;

	const glm::vec2 origin = FetchOrigin();
	std::string current = Describe(origin);
	if (current == builtFrom) return;
	builtFrom = std::move(current);

	rootElement->ClearChildren();

	//Hits take the first talisman in the stack, drawn rightmost, so a broken one
	//leaves from the right end and the rest stay where they are
	const auto& talismans = player->GetTalismans();
	const int count = static_cast<int>(talismans.size());
	for (int i = 0; i < count; ++i) {
		if (talismans[i]->GetIsBroken()) continue;

		const float x = spacing * static_cast<float>(count - 1 - i);
		BuildTalismanVisual(rootElement, talismans[i].get(), origin + glm::vec2(x, 0.0f), style);
	}
}

glm::vec2 HealthDisplay::FetchOrigin() const {
	if (!anchorTopLeft) return rootElement->GetPosition();

	//Offsets are reference pixels, so they scale with the rest of the UI. The talismans are
	//children of the container and move with its anchor, which the corner already accounts for.
	const glm::vec2 half = rootElement->GetInstance().renderer.GetUIHalfExtents();
	const glm::vec2 corner = glm::vec2(-half.x + leftOffset / DELUSIVE_PIXEL_SCALE, half.y - topOffset / DELUSIVE_PIXEL_SCALE) - rootElement->GetLayoutOffset();
	//Talismans are drawn centred, so step in by half of one to keep the first fully on screen
	return corner + glm::vec2(style.iconSize, -style.iconSize) * 0.5f;
}

//Everything the visuals depend on, so equal text means nothing needs rebuilding
std::string HealthDisplay::Describe(const glm::vec2& origin) const {
	//Settings are included so an inspector edit shows straight away
	std::string text = std::to_string(origin.x) + "," + std::to_string(origin.y) + "," + std::to_string(spacing)
		+ "," + std::to_string(style.iconSize) + "," + std::to_string(style.stringSize) + "," + std::to_string(style.stringSpacing)
		+ "," + std::to_string(style.stringXOffset) + "," + std::to_string(style.stringYOffset);

	for (const auto& talisman : player->GetTalismans()) {
		if (talisman->GetIsBroken()) continue;
		text += "|" + talisman->GetBaseTexture() + ":" + std::to_string(talisman->GetCurrentHP());
	}
	return text;
}
