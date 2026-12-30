#pragma once
#include <Delusive/Scripting/BehaviourScript.h>
#include <string>

class AnimatorComponent;
class EnemyAgent;
class PathfindingComponent;

//Base for enemy behaviour scripts. Override Update, call EnemyScript::Update first, then
//switch on GetState(). The base keeps the state, its timer and movement in sync with
//rewind; a script still adds a SyncTick line for each field of its own that play changes.
class EnemyScript : public BehaviourScript {
public:
	EnemyScript();

	void Update(float deltaTime) override;
	void SyncTick(TickState&) override;

	//Name of a state for the editor's live label, or null to show its number
	virtual const char* StateName(int) const { return nullptr; }
	//State and time in it, e.g. "Chase 1.2s"
	std::string GetDebugLabel() const;

	int GetState() const { return state; }
	float GetStateTime() const { return stateTime; }

protected:
	//Target - the one set on the script, otherwise the scene's player
	Agent* Target();
	bool HasTarget() { return Target() != nullptr; }
	glm::vec2 Position() const;
	glm::vec2 TargetPosition();
	float DistanceToTarget();
	//Unit vector toward the target, zero when on top of it
	glm::vec2 DirectionToTarget();
	//No wall between this enemy and the target
	bool CanSeeTarget();

	//Movement - paths around walls with a PathfindingComponent, otherwise a straight line.
	//Keeps going toward the goal until it arrives or Stop is called
	void MoveTo(const glm::vec2& goal);
	void MoveTo(const glm::vec2& goal, float speed);
	//Steps distance away from threat
	void MoveAway(const glm::vec2& threat, float distance);
	void Stop();
	bool HasArrived() const;
	//This tick's move as a unit vector, for facing and poses
	glm::vec2 GetMoveDirection() const;
	//The enemy's moveSpeed
	float GetSpeed() const;

	//States - SetState restarts the timer; StateStarted is true for the first tick in a state
	void SetState(int);
	bool StateStarted() const { return stateStarted; }
	bool InStateFor(float seconds) const { return stateTime >= seconds; }

	//Animation - poses are animator branches, flags and triggers drive its transitions
	bool Pose(const std::string& branch);
	bool Trigger(const std::string& flag);
	bool SetFlag(const std::string& flag, bool value);

	//Combat
	void HitAround(float radius, int damage);
	//Spawns an agent file (name in the agents folder, no extension), aimed at this script's target
	Agent* Spawn(const std::string& agent, const glm::vec2& position);
	void Die();

	EnemyAgent* GetEnemy() const;
	AnimatorComponent* GetAnimator() const;
	PathfindingComponent* GetPathfinding() const;

private:
	int state = 0;
	float stateTime = 0.0f;
	bool stateStarted = false;
	bool stateEntered = true;

	//Straight-line movement, when there is no PathfindingComponent
	glm::vec2 moveGoal = { 0.0f, 0.0f };
	glm::vec2 moveDirection = { 0.0f, 0.0f };
	float moveSpeed = 0.0f;
	bool moving = false;

	void StepMovement(float deltaTime);
};
