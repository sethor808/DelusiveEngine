#include <Delusive/Runtime/UI/UIElement.h>
#include <Delusive/Runtime/Core/DelusiveClone.h>
#include <Delusive/Runtime/Core/DelusiveCoreIncludes.h>
#include <Delusive/Runtime/UI/DelusiveUI.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Internal/Rendering/DelusiveRenderer.h>
#include <Delusive/Runtime/UI/UICanvas.h>
#include <Delusive/Runtime/Core/DelusiveFactory.h>
#include <Delusive/Runtime/Core/DelusiveLibrary.h>
#include <Delusive/Runtime/Core/DelusiveData.h>
#include <glm/ext/matrix_transform.hpp>
#include <algorithm>
#include <iostream>
#include <sstream>

UIElement::UIElement(DelusiveInstance& instance)
    : instance(instance), registry(std::make_unique<PropertyRegistry>()), id(UUID::GenerateRandom())
{
	//Derived constructors call RegisterProperties - calling it here would
	//dispatch to the base GetType(), which is pure virtual during base construction
}

UIElement::~UIElement() {
    if(parentCanvas) {
        parentCanvas->idManager.Unregister(id);
	}
}

void UIElement::LinkCanvas(UICanvas* canvas) {
    parentCanvas = canvas;
    for (auto& child : children) {
        if (child) {
            child->LinkCanvas(canvas);
        }
	}

    //Just for safe measures - probably extra code
	if (parentCanvas == nullptr) return;

	//Generate ID here since we may not be linked upwards until after construction
	parentCanvas->idManager.Register(this, id);
}

void UIElement::RegisterProperties(){
    registry->category = "UIElement";
    registry->type = GetType();

	registry->Register("id", &id);
	registry->Register("name", &name);
	registry->Register("enabled", &enabled);
	registry->Register("position", &position);
	registry->Register("size", &size);
	registry->Register("anchor", &anchor);
	registry->Hide("anchor");
}

void UIElement::Move(const glm::vec2& delta) {
	position += delta;
	for (auto& child : children) {
		child->Move(delta);
	}
}

void UIElement::Layout(const glm::vec2& margin, const glm::vec2& parentOffset) {
	layoutOffset = anchor == glm::vec2(0.0f) ? parentOffset : anchor * margin;
	for (auto& child : children) {
		child->Layout(margin, layoutOffset);
	}
}

void UIElement::SubmitQuad(unsigned int textureID, const glm::vec4& color) const {
	const glm::mat4 model =
		glm::translate(glm::mat4(1.0f), glm::vec3(GetScreenPosition(), 0.0f)) *
		glm::scale(glm::mat4(1.0f), glm::vec3(size, 1.0f));

	RenderCommand cmd;
	cmd.modelMatrix = model;
	cmd.color = color;
	cmd.textureID = textureID ? textureID : instance.renderer.CreateFallbackWhiteTexture();
	cmd.layer = 0;
	cmd.isUI = true;
	instance.renderer.Submit(cmd);
}

void UIElement::DrawText(DelusiveFont& font, const std::string& text, const glm::vec2& offset, const glm::vec4& color, const glm::mat4& projection) const {
	//Quads are batched until Flush, so draw them now or they would cover the text
	instance.renderer.Flush();
	font.DrawText(text, GetScreenPosition() + offset, color, projection);
}

bool UIElement::RemoveChild(UIElement* target) {
	auto found = std::find_if(children.begin(), children.end(),
		[target](const std::unique_ptr<UIElement>& child) { return child.get() == target; });
	if (found == children.end()) return false;

	children.erase(found);
	return true;
}

std::vector<UIElement*> UIElement::GetChildren() {
    std::vector<UIElement*> refs;
    refs.reserve(children.size());
    
    for (auto& c : children) {
        refs.push_back(c.get());
    }

    return refs;
}

void UIElement::DrawImGui() {
	if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
		UUID payload = id;

		ImGui::SetDragDropPayload(
			"UI_ELEMENT_UUID",
			&payload,
			sizeof(UUID)
		);

		ImGui::Text("UI Element");
		ImGui::Text("Type: %s", GetType());
		ImGui::Text("ID: %s", id.ToString().c_str());

		ImGui::EndDragDropSource();
	}

	registry->DrawImGui();
	DrawAnchorImGui();
	DrawChildrenImGui();
}

void UIElement::DrawAnchorImGui() {
	//A 3x3 grid of the screen's edges and corners, like the screen seen from the front
	static const char* labels[3][3] = {
		{ "TL", "T", "TR" },
		{ "L", "C", "R" },
		{ "BL", "B", "BR" },
	};

	ImGui::TextUnformatted("anchor");
	ImGui::SetItemTooltip("The screen edge this sticks to on screens wider or taller than 16:9.\nPosition is still where it sits on a 1920x1080 screen. C follows the parent.");

	for (int row = 0; row < 3; ++row) {
		for (int col = 0; col < 3; ++col) {
			const glm::vec2 value = { static_cast<float>(col - 1), static_cast<float>(1 - row) };
			const bool selected = anchor == value;

			ImGui::PushID(row * 3 + col);
			if (col > 0) ImGui::SameLine();
			if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
			if (ImGui::Button(labels[row][col], ImVec2(28.0f, 0.0f))) anchor = value;
			if (selected) ImGui::PopStyleColor();
			ImGui::PopID();
		}
	}
}

void UIElement::DrawChildrenImGui() {
	ImGui::SeparatorText("Children");

	//Removal waits until the loop is done so the list stays valid
	UIElement* toRemove = nullptr;

	for (size_t i = 0; i < SavedChildCount(); ++i) {
		auto& child = children[i];
		if (!child) continue;

		ImGui::PushID(child.get());
		const std::string label = "[" + std::string(child->GetType()) + "] " + child->GetName();
		const bool open = ImGui::TreeNodeEx("##child", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap, "%s", label.c_str());

		ImGui::SameLine(ImGui::GetContentRegionAvail().x - 40.0f);
		if (ImGui::SmallButton("Remove")) toRemove = child.get();

		if (open) {
			child->DrawImGui();
			ImGui::TreePop();
		}
		ImGui::PopID();
	}

	if (toRemove) RemoveChild(toRemove);

	if (ImGui::Button("+ Add Child Element", ImVec2(-FLT_MIN, 0))) {
		ImGui::OpenPopup("AddUIElementPopup");
	}

	if (ImGui::BeginPopup("AddUIElementPopup")) {
		std::string type = DelusiveUI::DrawUIElementAddMenu();
		if (!type.empty()) {
			auto newElement = DelusiveUI::CreateUIElementByType(type, instance);
			if (newElement) AddChild(std::move(newElement));
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

void UIElement::Deserialize(DelusiveParser::DataBlock& in) {
	registry->Deserialize(in);
	//Owned objects pull their recipes from the library, which is already populated
	registry->Resolve(instance);

	children.clear();

	auto list = in.properties.find("children");
	if (list == in.properties.end()) return;

	std::istringstream ids(list->second);
	std::string idText;

	while (ids >> idText) {
		UUID childID;
		childID.FromString(idText);

		const DelusiveParser::DataBlock* recipe = instance.delusiveLibrary.Find(childID);
		if (!recipe) {
			std::cerr << "[UIElement] Missing child recipe " << idText << " for " << name << std::endl;
			continue;
		}

		std::unique_ptr<UIElement> child = DelusiveBuild<UIElement>(*recipe, instance);
		if (!child) continue;

		child->LinkCanvas(parentCanvas);
		children.push_back(std::move(child));
	}
}

void UIElement::Serialize(DelusiveParser::DataBlock& out) const {
	registry->Serialize(out);

	//Ownership is a UUID list - each child writes its own block
	std::ostringstream ids;
	for (size_t i = 0; i < SavedChildCount(); ++i) {
		if (children[i]) ids << children[i]->GetID().ToString() << " ";
	}
	out.properties["children"] = ids.str();
}

std::unique_ptr<UIElement> UIElement::Clone() const {
	return DelusiveClone<UIElement>(*this, instance);
}

void UIElement::CollectBlocks(std::vector<DelusiveParser::DataBlock>& out) const {
	DelusiveParser::DataBlock self;
	Serialize(self);
	self.id = id;
	out.push_back(std::move(self));

	CollectOwned(out);

	for (size_t i = 0; i < SavedChildCount(); ++i) {
		if (children[i]) children[i]->CollectBlocks(out);
	}
}

void UIElement::CollectOwned(std::vector<DelusiveParser::DataBlock>& out) const {
	registry->Collect(out);
}
