#pragma once
#include <Delusive/Runtime/Combat/AttackSet.h>
#include <Delusive/Runtime/Core/DelusiveInstance.h>
#include <string>

class Agent;
class AnimatorComponent;
class PropertyRegistry;
class TickState;
struct HitData;

//Plays an agent's attack set: each attack plays its pose branch, whose frame hitboxes land
//the hit, then holds; a press buffered by the hold's end chains on, otherwise the recovery
//plays out. The player feeds it input, enemy scripts start attacks by name.
class AttackRunner {
public:
	AttackRunner(Agent& owner, DelusiveInstance&);

	void RegisterProperties(PropertyRegistry&);
	void DrawImGui();
	void SyncTick(TickState&);

	//Replaces the linked set for this run, unsaved edits included
	void SetAttacks(const DelusiveAttacks::Set&);

	//Remembers the press for a few ticks, until an opener or follow-up can use it
	void Buffer(DelusiveAttacks::Press);
	//One tick. canStart: free to begin a chain; stickX: the stick, for forward and back
	void Update(float stickX, bool canStart);
	//Starts an attack directly; false when the set has none by that name
	bool Start(const std::string& attackName);
	void End();

	bool IsAttacking() const { return current >= 0; }
	//Past the hold, so dodges and swaps may cancel the rest
	bool IsRecovering() const;
	//The attack being played, or an invalid id
	UUID GetCurrentID() const;
	//Puts the current attack's damage and hit stop on a hit
	void ModifyHit(HitData&) const;

private:
	Agent& owner;
	DelusiveInstance& instance;

	UUID setID;
	DelusiveAttacks::Set set;
	bool linked = false;

	//Index into the set's attacks
	int current = -1;
	int timer = 0;
	DelusiveAttacks::Press buffered = DelusiveAttacks::Press::Light;
	int bufferTicks = 0;
	bool pausedPress = false;
	//Branch to return to when the chain ends
	std::string idleBranch;

	AnimatorComponent* FetchAnimator() const;
	//Links on first use, once the owner's components are loaded
	void EnsureLinked();
	//Plays what the buffered press leads to; false when nothing matches
	bool Follow(const std::vector<DelusiveAttacks::Link>&, float stickX);
	void Play(int);
};
