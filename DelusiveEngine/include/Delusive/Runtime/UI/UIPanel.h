#pragma once
#include <Delusive/Runtime/UI/UIElement.h>
#include <glm/glm.hpp>
#include <GL/glew.h>

class UIPanel : public UIElement {
public:
    UIPanel(DelusiveInstance&);

    void SetTexture(GLuint texture);
    void SetColor(const glm::vec4& color);

    void Draw(const glm::mat4& proj) override;
    void HandleMouse(const glm::vec2&, bool) override {}

    const char* GetType() const override { return "UIPanel"; }
    void RegisterProperties() override;
private:
    glm::vec4 color = { 0.1f, 0.1f, 0.1f, 0.85f };

    GLuint texture = 0;
};