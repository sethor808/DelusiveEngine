#include <Delusive/Runtime/UI/UIImage.h>
#include <Delusive/Internal/Rendering/DelusiveRenderer.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <imgui/imgui.h>

UIImage::UIImage(DelusiveInstance& instance)
	: UIElement(instance)
{
	Init();
}

void UIImage::Init() {
	name = "UIImage";
	textureData.texturePath = DEFAULT_SPRITE;
	textureData.textureID = instance.renderer.GetTexture(textureData.texturePath);

	RegisterProperties();
}

void UIImage::RegisterProperties() {
	UIElement::RegisterProperties();
	registry->Register("textureData", &textureData);
}

void UIImage::Update(float deltaTime) {
	UIElement::Update(deltaTime);
}

void UIImage::DrawImGui() {
	UIElement::DrawImGui();

	textureData.textureID = instance.renderer.GetTexture(textureData.texturePath);
}

void UIImage::SetTexturePath(const std::string& path) {
	textureData.texturePath = path;
	textureData.textureID = instance.renderer.GetTexture(textureData.texturePath);
}

void UIImage::Draw(const glm::mat4& projection) {
	if (!enabled) return;

	SubmitQuad(textureData.textureID, glm::vec4(1.0f));

	for (auto& child : children) {
		child->Draw(projection);
	}
}
