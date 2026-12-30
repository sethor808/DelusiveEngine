#pragma once
//#include <Delusive/Runtime/Core/DelusiveInstance.h>
#include <Delusive/Runtime/Core/DelusiveParser.h>
#include <memory>
#include <glm/glm.hpp>
#include <Delusive/Runtime/Core/IDLink.h>
#include <Delusive/Runtime/Core/UUID.h>

class Agent;
class PropertyRegistry;
class TickState;
struct HitData;

class BehaviourScript {
public:
    BehaviourScript();
	virtual ~BehaviourScript();

    BehaviourScript(const BehaviourScript&) = delete;
    BehaviourScript& operator=(const BehaviourScript&) = delete;
    BehaviourScript(BehaviourScript&&) noexcept = default;
    BehaviourScript& operator=(BehaviourScript&&) noexcept = default;

    void DrawImGui();
	virtual void Update(float deltaTime);
	//Dev rewind: saves or restores the live state a tick changes
	virtual void SyncTick(TickState&);
    virtual std::string GetType() const = 0;
    virtual void RelocateReferences();

	//Called by the owner when it takes a hit, and once when that hit kills it
	virtual void OnHit(const HitData&) {}
	virtual void OnDeath() {}

	//Identity handles
	UUID GetID() const { return id; }
	void SetID(UUID newID) { id = newID; }

	//Getters and Setters
	virtual Agent* GetOwner() const { return owner.get(); }
    virtual void SetOwner(Agent*);
	virtual Agent* GetTarget() const { return target.get(); }
    UUID GetTargetID() const;
    virtual void SetTarget(Agent* _target);
	virtual void SetMovementSpeed(float speed) { movementSpeed = speed; }
	virtual float GetMovementSpeed() const { return movementSpeed; }

    //Serialization
    void Serialize(std::ostream&) const;
    void Serialize(DelusiveParser::DataBlock&) const;
    void Deserialize(DelusiveParser::DataBlock&);
    //Emits this script's block - clone with DelusiveClone
    void CollectBlocks(std::vector<DelusiveParser::DataBlock>& out) const;

    virtual void RegisterProperties();
protected:
    UUID id;
    DelusiveLink<Agent> owner;
    DelusiveLink<Agent> target;

    std::unique_ptr<PropertyRegistry> registry;
	glm::vec2 direction = { 0,0 };
	float movementSpeed = 1.0f;
};