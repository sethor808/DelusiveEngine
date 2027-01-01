#pragma once
#include <Delusive/Runtime/Core/DelusiveInstance.h>
#include <Delusive/Runtime/Core/DelusiveParser.h>
#include <Delusive/Runtime/Utils/DelusiveUtils.h>
#include <Delusive/Runtime/Core/UUID.h>
#include <glm/glm.hpp>
#include <string>
#include <memory>

class Agent;
class PropertyRegistry;
class TickState;
struct TransformComponent;

class Component {
public:
	std::unique_ptr<TransformComponent> transform;
	Component(DelusiveInstance&); // new overload
	Component() = delete;

	Component(const Component&) = delete;
	Component& operator=(const Component&) = delete;
	Component(Component&&) noexcept = default;
	Component& operator=(Component&&) noexcept = default;

	virtual ~Component();
	//Save then load in memory, see DelusiveClone
	std::unique_ptr<Component> Clone() const;

	virtual void RegisterProperties();

    virtual void Update(float) {};
	virtual void Draw(const glm::mat4& projection) const {};
	//Dev rewind: saves or restores the live state a tick changes
	virtual void SyncTick(TickState&);
	virtual void DrawImGui();
	virtual void SetEditorMode(bool editor) { editorMode = editor; }
	virtual void SetLocalTransform(const glm::vec2&, const glm::vec2&, float) {}
	
	virtual const char* GetType() const = 0;
	virtual const std::string GetName() const {return name;}
	virtual void SetName(const std::string&);

	//Mouse handler hook
	virtual void HandleMouse(const glm::vec2&, bool) {}
	virtual bool IsDragging() const { return isDragging; }
	//True while the editor is dragging one of the component's own handles
	virtual bool IsDraggingHandle() const { return false; }

	virtual void SetOwner(Agent* agent) { this->owner = agent; }
	Agent* GetOwner() const { return owner; }

	void SetEnabled(bool enabled) { this->enabled = enabled; }
	bool IsEnabled() const { return this->enabled; }

	virtual bool ToDelete() const { return toDelete; }
	void MarkToDelete() { toDelete = true; }

    const UUID GetID() const {return id; }
	void SetID(UUID id) { this->id = id; }

	//Block entry points - the registry still does the work, these only expose it
	virtual void Serialize(DelusiveParser::DataBlock& out) const;
	virtual void Deserialize(DelusiveParser::DataBlock& in);
	//Appends this component's owned objects as their own blocks
	void CollectOwned(std::vector<DelusiveParser::DataBlock>& out) const;
	//Emits this component then everything it owns, flat
	void CollectBlocks(std::vector<DelusiveParser::DataBlock>& out) const;
protected:
	DelusiveInstance& instance;
	std::unique_ptr<PropertyRegistry> registry;
	Agent* owner = nullptr;
	bool editorMode = false;
	std::string name;
	UUID id;
	bool enabled = true;
	bool isDragging = false;
	bool toDelete = false;
};