#include <Delusive/Runtime/UI/UIPanel.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>

UIPanel::UIPanel(DelusiveInstance& instance)
    : UIElement(instance)
{
    name = "UIPanel";

    RegisterProperties();
}

void UIPanel::RegisterProperties() {
    UIElement::RegisterProperties();
    //texture is a GL handle set at runtime, not authored data
    registry->Register("color", &color);
}

void UIPanel::SetTexture(GLuint tex) {
    texture = tex;
}

void UIPanel::SetColor(const glm::vec4& c) {
    color = c;
}

void UIPanel::Draw(const glm::mat4& projection) {
    if (!enabled) return;

    SubmitQuad(texture, color);
    UIElement::Draw(projection);
}