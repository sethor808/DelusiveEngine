#pragma once
#include <Delusive/Runtime/UI/UIElement.h>
#include <Delusive/Runtime/Core/DelusiveData.h>

class UIButton : public UIElement {
public:
	UIButton(DelusiveInstance&);
	UIButton(const std::string& label, const glm::vec2& position);

    bool SupportsClick() const override { return true; }

	void Init();
	void RegisterProperties() override;

	void Update(float) override {}
	void Draw(const glm::mat4& proj) override;
	void HandleMouse(const glm::vec2& mouse, bool mouseDown) override;
	void SetTexturePath(const std::string&);

    void SetLabel(std::string& label) { this->label = label; }
	void SetOnClick(std::function<void()>) override;
	void Click() override;
	void SetFocused(bool _focused) override { focused = _focused; }

	const char* GetType() const override { return "UIButton"; }
	void Deserialize(DelusiveParser::DataBlock& in) override;
private:
	std::string label = "";
	//UI state actions on click, applied pop, then goto, then push
	std::string gotoState;
	std::string pushState;
	bool popState = false;

	bool wasDown = false;
	bool focused = false;
	std::function<void()> onClick;

	DelusiveTexture buttonTexture;
	DelusiveFont buttonFont;

	glm::vec4 fontColor = { 1, 1, 1, 1 };
	glm::vec2 textOffset = { 8, 8 };
};