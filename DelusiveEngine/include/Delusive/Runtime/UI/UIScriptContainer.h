#pragma once
#include <Delusive/Runtime/UI/UIElement.h>
#include <Delusive/Runtime/Scripting/ScriptManager.h>

class UIScript;

class UIScriptContainer : public UIElement {
public:
    UIScriptContainer() = delete;
    UIScriptContainer(const UIScriptContainer&) = delete;
    UIScriptContainer& operator=(const UIScriptContainer&) = delete;
    UIScriptContainer(UIScriptContainer&&) noexcept = default;
    UIScriptContainer& operator=(UIScriptContainer&&) noexcept = default;

    UIScriptContainer(DelusiveInstance&);

    void LinkCanvas(UICanvas* canvas) override;

    void RegisterProperties() override;
    void SetScript(std::unique_ptr<UIScript>);
    UIScript* GetScript() const { return script.get(); }
    void Update(float) override;

	const char* GetType() const override { return "UIScriptContainer"; }
    void DrawImGui() override;
	//The script builds its children each run, so none are saved
	size_t SavedChildCount() const override { return 0; }
private:
    DelusiveObject<UIScript> script;

	void DrawChildrenImGui() override;
};
