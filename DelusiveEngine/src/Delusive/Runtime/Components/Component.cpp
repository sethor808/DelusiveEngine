#include <Delusive/Runtime/Components/Component.h>
#include <Delusive/Runtime/Core/DelusiveClone.h>
#include <Delusive/Runtime/Core/DelusiveCoreIncludes.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <Delusive/Runtime/Components/TransformComponent.h>
#include <Delusive/Internal/Rendering/DelusiveRenderer.h>
#include <Delusive/Runtime/Core/DelusiveFactory.h>
#include <Delusive/Runtime/Core/DelusiveLibrary.h>
#include <iostream>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <sstream>
#include <Delusive/Runtime/Core/TickState.h>

Component::Component(DelusiveInstance& instance)
    :   instance(instance),
        registry(std::make_unique<PropertyRegistry>()), transform(std::make_unique<TransformComponent>())
{
    //Derived constructors call RegisterProperties - calling it here would
    //dispatch to the base GetType(), which is pure virtual during base construction
}

Component::~Component() = default;

std::unique_ptr<Component> Component::Clone() const {
    return DelusiveClone<Component>(*this, instance);
}

void Component::CollectBlocks(std::vector<DelusiveParser::DataBlock>& out) const {
    DelusiveParser::DataBlock self;
    Serialize(self);
    self.id = id;
    out.push_back(std::move(self));

    CollectOwned(out);
}

void Component::RegisterProperties() {
    registry->category = "Component";
    registry->type = GetType();

    registry->Register("id", &id);
	transform->RegisterProperties(*registry);
	registry->Register("name", &name);
	registry->Register("enabled", &enabled);
}

void Component::SetName(const std::string& newName) {
	name = newName;
}

void Component::DrawImGui() {
	registry->DrawImGui();
}
void Component::Deserialize(DelusiveParser::DataBlock& in) {
	registry->Deserialize(in);
	//Owned objects pull their recipes from the library, which is already populated
	registry->Resolve(instance);
}

void Component::Serialize(DelusiveParser::DataBlock& out) const {
	registry->Serialize(out);
}

void Component::CollectOwned(std::vector<DelusiveParser::DataBlock>& out) const {
	registry->Collect(out);
}

void Component::SyncTick(TickState& state) {
	state.Sync(enabled);
	state.Sync(toDelete);
	if (transform) state.Sync(*transform);
}
