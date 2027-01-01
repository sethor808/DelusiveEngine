#include <Delusive/Runtime/UI/UIButton.h>
#include <Delusive/Runtime/Core/DelusiveCoreIncludes.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <Delusive/Runtime/UI/UICanvas.h>
#include <Delusive/Runtime/Scene/UIManager.h>
#include <imgui/imgui.h>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

UIButton::UIButton(DelusiveInstance& instance)
	: UIElement(instance)
{
	Init();
}

void UIButton::Init() {
	buttonTexture.texturePath = "../assets/ui/default_button.png";

	buttonTexture.textureID = instance.renderer.GetTexture(buttonTexture.texturePath);
	if (buttonTexture.textureID == 0) {
		buttonTexture.textureID = instance.renderer.CreateFallbackWhiteTexture();
	}

	// Font initialization (leave as-is if your Font class handles its own resources)
	buttonFont.fontPath = DEFAULT_FONT;
	buttonFont.fontSize = 16;
	buttonFont.Init();

	RegisterProperties();
}

void UIButton::Deserialize(DelusiveParser::DataBlock& in) {
	UIElement::Deserialize(in);

	//Init resolved the defaults before the saved paths arrived
	buttonTexture.textureID = instance.renderer.GetTexture(buttonTexture.texturePath);
	if (buttonTexture.textureID == 0) {
		buttonTexture.textureID = instance.renderer.CreateFallbackWhiteTexture();
	}
	if (!buttonFont.fontPath.empty()) {
		buttonFont.SetFont(buttonFont.fontPath, 48.0f);
	}
}

void UIButton::RegisterProperties() {
	UIElement::RegisterProperties();
	registry->Register("Label", &label);
	registry->Register("ButtonTexture", &buttonTexture);
	registry->Register("Font", &buttonFont);
	registry->Register("FontColor", &fontColor);
	registry->Register("TextOffset", &textOffset);
	registry->Register("GotoState", &gotoState);
	registry->Register("PushState", &pushState);
	registry->Register("PopState", &popState);
}

void UIButton::SetOnClick(std::function<void()> callback) {
	onClick = std::move(callback);
}

void UIButton::Draw(const glm::mat4& projection) {
	if (!enabled) return;

	SubmitQuad(buttonTexture.textureID, focused ? glm::vec4(1.0f, 0.85f, 0.4f, 1.0f) : glm::vec4(1.0f));
	DrawText(buttonFont, label, textOffset, fontColor, projection);

	UIElement::Draw(projection);
}

void UIButton::SetTexturePath(const std::string& path) {

}

void UIButton::HandleMouse(const glm::vec2& mouse, bool mouseDown) {
	if (!enabled) return;

	//Quads are drawn centred on their position
	glm::vec2 offset = glm::abs(mouse - GetScreenPosition());
	bool inside = offset.x <= size.x * 0.5f && offset.y <= size.y * 0.5f;
	bool clicked = inside && !wasDown && mouseDown;
	wasDown = mouseDown;

	if (!clicked) {
		UIElement::HandleMouse(mouse, mouseDown);
		return;
	}

	Click();
}

void UIButton::Click() {
	if (onClick) onClick();

	UIManager* manager = parentCanvas ? parentCanvas->GetManager() : nullptr;
	if (!manager) return;

	if (popState) manager->PopState();
	if (!gotoState.empty()) manager->SetState(gotoState);
	if (!pushState.empty()) manager->PushState(pushState);
}
