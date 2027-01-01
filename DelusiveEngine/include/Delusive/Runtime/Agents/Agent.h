#pragma once
#include <Delusive/Runtime/Core/DelusiveInstance.h>
#include <memory>
#include <vector>
#include <algorithm>
#include <type_traits>
#include <string>
#include <fstream>
#include <Delusive/Runtime/Components/TransformComponent.h>
#include <Delusive/Runtime/Editor/EditorInterface.h>
#include <Delusive/Runtime/Player/PlayerInputState.h>
#include <Delusive/Runtime/Core/UUID.h>

class Component;
class ColliderComponent;
class PropertyRegistry;
class Scene;
class TickState;
struct HitData;

class Agent {
public:
    explicit Agent(DelusiveInstance&);
    Agent() = delete;
    virtual ~Agent();

    //Mandatory virtuals
    //Save then load in memory, see DelusiveClone - scene is linked before loading
    std::unique_ptr<Agent> Clone(Scene*) const;
    virtual std::string GetType() const = 0;

    //Base Gameplay hooks
    virtual void Update(float);
    virtual void Draw(const glm::mat4&) const; //Probably can be removed/changed
	//Dev rewind: saves or restores the live state a tick changes, components included
	virtual void SyncTick(TickState&);

    //Editor
    virtual void DrawImGui();

    //Identity Handles
    UUID GetID() const { return id; }
    void SetID(UUID newID) { id = newID; }

    //Block entry points - the registry does the field work, these add the owned component list
    void Serialize(DelusiveParser::DataBlock& out) const;
    void Deserialize(DelusiveParser::DataBlock& in);
    //Emits this agent plus every component it owns, flat
    void CollectBlocks(std::vector<DelusiveParser::DataBlock>& out) const;

    //Builds through DelusiveFactory<Agent> - shared by scene and agent file loading
    static std::unique_ptr<Agent> FromRecipe(const DelusiveParser::DataBlock&, DelusiveInstance&, Scene* scene = nullptr);

    //Agent files hold one agent plus its components. Loading re-reads the file;
    //saving to another agent's file gives the copy fresh ids (remapped = reload it).
    static std::unique_ptr<Agent> LoadFromFile(const std::string& path, DelusiveInstance&, Scene* scene = nullptr);
    bool SaveToFile(const std::string& path, bool* remapped = nullptr);

    //Links
    virtual void LinkScene(Scene* scene) { sceneLink = scene; }
    Scene* GetScene() const { return sceneLink; }

    //Property managers
    virtual void RegisterProperties();
    void SetPosition(const glm::vec2&);
    void SetRotation(float);
    void SetScale(const glm::vec2&);
    void SetTransform(TransformComponent&);
    TransformComponent& GetTransform();
    TransformComponent& GetTransform() const;

    //Editing Tools
    void SetEditorMode(bool);
    void HandleMouse(const glm::vec2&, bool);

    // Component Handling
    void AddRawComponent(std::unique_ptr<Component> component);
	//Collider components plus the animator's current frame boxes - what physics sees.
	//Refilled on every call; the list stays valid until the next call
	const std::vector<ColliderComponent*>& GetColliders();

    template<typename T>
    T* GetComponentOfType() {
        for (auto& comp : components) {
            if (T* casted = dynamic_cast<T*>(comp.get()))
                return casted;
        }
        return nullptr;
    }

    template<typename T>
    std::vector<T*> GetComponentsOfType() {
        std::vector<T*> result;
        GetComponentsOfType(result);
        return result;
    }

    //Fills a caller owned list, so per-frame callers can reuse one vector
    template<typename T>
    void GetComponentsOfType(std::vector<T*>& result) {
        static_assert(std::is_base_of<Component, T>::value, "T must be derived from Component");

        result.clear();
        for (auto& comp : components) {
            if (T* casted = dynamic_cast<T*>(comp.get())) {
                result.push_back(casted);
            }
        }
    }

    template<typename T, typename... Args>
    T* AddComponent(Args&&... args) {
        static_assert(std::is_base_of<Component, T>::value,
            "T must derive from Component");

        // Inject the renderer reference before forwarded args
        auto component = std::make_unique<T>(instance, std::forward<Args>(args)...);
        component->SetOwner(this);
        if (!component->GetID().IsValid()) {
            component->SetID(UUID::GenerateRandom());
        }
        
        T* ptr = component.get();
        components.push_back(std::move(component));
        componentLookup[ptr->GetID()] = ptr;

        return ptr;
    }

    template<typename T, typename... Args>
    T* AddComponent(std::ifstream& in, Args&&... args) {
        static_assert(std::is_base_of<Component, T>::value,
            "T must derive from Component");

        auto component = std::make_unique<T>(instance, std::forward<Args>(args)...);

        T* ptr = component.get();
        components.push_back(std::move(component));
        if (ptr) {
            ptr->SetOwner(this);
            ptr->Deserialize(in);

            // Ensure component has a valid UUID after deserialization.
            // If the serialized data did not include an ID (or included an invalid one),
            // generate a new UUID so we don't end up with many zero-UUIDs.
            if (!ptr->GetID().IsValid()) {
                ptr->SetID(UUID::GenerateRandom());
            }

            componentLookup[ptr->GetID()] = ptr;
        }

        return ptr;
    }

    template<typename T>
    T* GetComponent() const {
        for (const auto& c : components) {
            if (auto ptr = dynamic_cast<T*>(c.get())) {
                return ptr;
            }
        }
        return nullptr;
    }

    template<typename T>
    void RemoveComponent() {
        components.erase(
            std::remove_if(
                components.begin(),
                components.end(),
                [](const std::unique_ptr<Component>& c) {
                    return dynamic_cast<T*>(c.get()) != nullptr;
                }
            ),
            components.end()
        );
    }

    Component* GetComponentByID(UUID);
    const std::vector<std::unique_ptr<Component>>& GetComponents() const;
    void RemoveComponentByPointer(Component*);
    //Moves a component earlier (negative) or later in the list
    void MoveComponent(Component*, int delta);
    //Just the agent's own fields - the scene inspector draws components itself
    virtual void DrawPropertiesImGui();

    //Data
    void SetName(const std::string& n) { name = n; }
    const std::string& GetName() const { return name; }

    //Gameplay calls
    virtual void HandleInput(const PlayerInputState&) {}
    //Static agents block solids but are never moved by collision resolution
    virtual bool IsStatic() const { return false; }
	//0 = no team; hit/hurt boxes on the same team ignore each other
	int GetTeam() const { return team; }
	void SetTeam(int _team) { team = _team; }
	//HitEvent on the agent hit (false if it ignored the hit), LandHitEvent on the attacker
	virtual bool HitEvent(const HitData&) { return false; }
	virtual void LandHitEvent(const HitData&) {}
	//Attacker's last say on a hit before the target takes it
	virtual void ModifyOutgoingHit(HitData&) const {}
	//Scales this agent's hitboxes only
	virtual float GetHitboxScale() const { return 1.0f; }
	//Hits every agent off this agent's team within radius, e.g. explosions
	void HitAround(float radius, int damage);
	std::vector<Agent*> FetchTargetsWithin(const glm::vec2& centre, float radius) const;
	//The scene removes destroyed agents at the end of its update
	void Destroy() { toDelete = true; }
	bool IsDestroyed() const { return toDelete; }

	//Hit flash: sprites blend toward white, fading over the given seconds
	void Flash(float seconds) { flashTimer = flashDuration = seconds; }
	float GetFlash() const { return flashDuration > 0.0f ? flashTimer / flashDuration : 0.0f; }
	void TickFlash(float deltaTime) { flashTimer = std::max(flashTimer - deltaTime, 0.0f); }

protected:
    TransformComponent transform;
    DelusiveInstance& instance;
    Scene* sceneLink = nullptr;
    //uint64_t id = 0; REMOVED FOR UUID SYSTEM
    UUID id;

    bool editorMode = false;
	bool toDelete = false;
	int team = 0;
	float flashTimer = 0.0f;
	float flashDuration = 0.0f;
    InteractionState interaction;

    std::vector<std::unique_ptr<Component>> components;
    std::unordered_map<UUID, Component*, UUID::Hash> componentLookup;
	std::vector<ColliderComponent*> colliders;

    //std::string name;
    std::string name;
    std::string type;
    uint64_t nextComponentID = 0;
    std::unique_ptr<PropertyRegistry> registry;

};