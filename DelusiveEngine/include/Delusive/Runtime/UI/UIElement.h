#pragma once
#include <Delusive/Runtime/Core/DelusiveInstance.h>
#include <Delusive/Runtime/Core/DelusiveParser.h>
#include <string>
#include <vector>
#include <memory>
#include <glm/glm.hpp>
#include <functional>
#include <Delusive/Runtime/Utils/DelusiveUtils.h>
#include <Delusive/Runtime/Player/PlayerInputState.h>
#include <imgui/imgui.h>
#include <Delusive/Runtime/Core/UUID.h>
#include <Delusive/Runtime/UI/DelusiveUI.h>

class PropertyRegistry;
class UICanvas;
struct DelusiveFont;

class UIElement {
public:
	UIElement() = delete;
	UIElement(const UIElement&) = delete;
	UIElement& operator=(const UIElement&) = delete;
	UIElement(UIElement&&) noexcept = default;
	UIElement& operator=(UIElement&&) noexcept = default;
	UIElement(DelusiveInstance& instance);
    
    DelusiveInstance& GetInstance() { return instance; }

	virtual void RegisterProperties();
	//Save then load in memory, see DelusiveClone
	std::unique_ptr<UIElement> Clone() const;
	virtual const char* GetType() const = 0;

	virtual ~UIElement();

	virtual void LinkCanvas(UICanvas* canvas);
    virtual bool SupportsClick() const { return false; }
    virtual void SetOnClick(std::function<void()>) {}
	//Gamepad menu navigation: a focused element shows it and confirm clicks it
	virtual void Click() {}
	virtual void SetFocused(bool) {}

	virtual void Update(float deltaTime) {
		for (auto& child : children) {
			child->Update(deltaTime);
		}
	}

	//A disabled element hides and ignores input for its whole subtree
	virtual void Draw(const glm::mat4& proj) {
		if (!enabled) return;
		for (auto& child : children) {
			child->Draw(proj);
		}
	}

	virtual void HandleMouse(const glm::vec2& mousePos, bool mouseDown) {
		if (!enabled) return;
		for (auto& child : children) {
			child->HandleMouse(mousePos, mouseDown);
		}
	}

	virtual void HandleInput(const PlayerInputState& input) {
		for (auto& child : children) {
			child->HandleInput(input);
		}
	}
	
	template<typename T, typename... Args>
	T* AddChild(Args&&... args) {
		auto child = std::make_unique<T>(instance, std::forward<Args>(args)...);
		T* ptr = child.get();
		child->LinkCanvas(parentCanvas);
		children.push_back(std::move(child));
		return ptr;
	}

	void AddChild(std::unique_ptr<UIElement> element) {
		element->LinkCanvas(parentCanvas);
		children.push_back(std::move(element));
	}

	std::vector<UIElement*> GetChildren();
	bool RemoveChild(UIElement*);

    void ClearChildren() { children.clear(); }
	
	UUID GetID() const { return id; }
	void SetID(UUID newID) { id = newID; }

	//Block entry points - the registry does the field work, these add the child list
	virtual void Serialize(DelusiveParser::DataBlock& out) const;
	virtual void Deserialize(DelusiveParser::DataBlock& in);
	//Appends this element's owned objects as their own blocks
	void CollectOwned(std::vector<DelusiveParser::DataBlock>& out) const;
	//Emits this element, its owned objects and its children, flat
	void CollectBlocks(std::vector<DelusiveParser::DataBlock>& out) const;
	//Children saved and shown in the editor, from the front - the rest are built at runtime
	virtual size_t SavedChildCount() const { return children.size(); }

	void SetName(const std::string& _name) { name = _name; }
	void SetEnabled(bool _enabled) { enabled = _enabled; }
    bool GetEnabled() { return enabled; }
    UICanvas* GetCanvas() { return parentCanvas; }
	void SetSize(const glm::vec2& _size) { size = _size; }
    const glm::vec2& GetSize() const { return size; }
	const std::string& GetName() const { return name; }
	const glm::vec2& GetPosition() const { return position; }
	void SetPosition(const glm::vec2& pos) { position = pos; }
	//Shifts this element and its whole subtree
	virtual void Move(const glm::vec2& delta);

	//Anchoring: -1 to 1 per axis, the screen edge the element sticks to when the screen is wider
	//or taller than the reference one. Children without their own anchor follow their parent.
	const glm::vec2& GetAnchor() const { return anchor; }
	void SetAnchor(const glm::vec2& _anchor) { anchor = _anchor; }
	void Layout(const glm::vec2& margin, const glm::vec2& parentOffset);
	const glm::vec2& GetLayoutOffset() const { return layoutOffset; }
	//Where the element shows on the current screen
	glm::vec2 GetScreenPosition() const { return position + layoutOffset; }

	virtual void DrawImGui();
protected:
	//Inspector sections, so a subclass can change one without redrawing the rest
	virtual void DrawChildrenImGui();
	void DrawAnchorImGui();

	//Shared drawing: a quad centred on the screen position, and text on top of what came before
	void SubmitQuad(unsigned int textureID, const glm::vec4& color) const;
	void DrawText(DelusiveFont&, const std::string&, const glm::vec2& offset, const glm::vec4& color, const glm::mat4& projection) const;

	UUID id;
	UICanvas* parentCanvas = nullptr; //Shallow copy
	DelusiveInstance& instance;
	std::unique_ptr<PropertyRegistry> registry;
	std::string name;
	bool enabled = true;
	glm::vec2 position = { 0,0 };
	glm::vec2 size = { 1,1 };
	glm::vec2 anchor = { 0.0f, 0.0f };
	//Runtime only, from the last Layout
	glm::vec2 layoutOffset = { 0.0f, 0.0f };
	std::vector<std::unique_ptr<UIElement>> children;
};