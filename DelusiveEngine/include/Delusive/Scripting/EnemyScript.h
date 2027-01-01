#pragma once
#include <Delusive/Runtime/Combat/AttackSet.h>
#include <Delusive/Scripting/BehaviourScript.h>
#include <cstdint>
#include <string>

class AnimatorComponent;
class EnemyAgent;
class PathfindingComponent;
class PathfindingSystem;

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
	bool InRange(float min, float max) { return DistanceToTarget() >= min && DistanceToTarget() <= max; }
	//Units per second, measured from how the target moved last tick
	glm::vec2 GetTargetVelocity() const { return targetVelocity; }
	//Where the target will be in seconds if it keeps going, for leading shots and cut-offs
	glm::vec2 PredictTargetPosition(float seconds);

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

	//Moves - call every tick while the move should run. Each one picks where to be this tick
	//and walks there, so walls, pathing and rewind are handled for them
	//Walks at the target and stops within stopDistance
	void Chase(float stopDistance);
	//Backs off when closer than min, closes in when further than max, holds still between
	void KeepDistance(float min, float max);
	//Circles the target at radius, turning back by itself when a wall is in the way
	void Orbit(float radius);
	void ReverseOrbit() { orbitDirection = -orbitDirection; }
	//Curves in toward goal instead of walking straight; bend -1 to 1 picks the side and how wide
	void ArcTo(const glm::vec2& goal, float bend);
	//Comes round the target, at radius, to the side away from where it is heading
	void Flank(float radius);
	//Drifts between random spots within radius of where it first stood
	void Wander(float radius);

	//Bursts - committed movement over a fixed time, fast at the start and easing out.
	//Other movement calls wait until it ends; a wall ends it early, Stop cancels it
	void Dash(const glm::vec2& direction, float distance, float seconds);
	//Dashes at the target
	void Lunge(float distance, float seconds);
	bool IsDashing() const { return dashTime < dashDuration; }

	//States - SetState restarts the timer; StateStarted is true for the first tick in a state
	void SetState(int);
	bool StateStarted() const { return stateStarted; }
	bool InStateFor(float seconds) const { return stateTime >= seconds; }

	//Animation - poses are animator branches, flags and triggers drive its transitions
	bool Pose(const std::string& branch);
	bool Trigger(const std::string& flag);
	bool SetFlag(const std::string& flag, bool value);

	//Attacks from the enemy's attack set: its pose, hitboxes, damage and timing in one call.
	//FollowUp presses on along the chain, as a player would
	bool StartAttack(const std::string& name);
	void FollowUp(DelusiveAttacks::Press = DelusiveAttacks::Press::Light);
	bool IsAttacking() const;
	void StopAttack();

	//Combat
	void HitAround(float radius, int damage);
	//Spawns an agent file (name in the agents folder, no extension), aimed at this script's target
	Agent* Spawn(const std::string& agent, const glm::vec2& position);
	void Die();

	EnemyAgent* GetEnemy() const;
	AnimatorComponent* GetAnimator() const;
	PathfindingComponent* GetPathfinding() const;
	PathfindingSystem* GetPathfindingSystem() const;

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

	//Moves
	glm::vec2 lastTargetPosition = { 0.0f, 0.0f };
	glm::vec2 targetVelocity = { 0.0f, 0.0f };
	glm::vec2 targetHeading = { 1.0f, 0.0f };
	bool trackingTarget = false;
	int orbitDirection = 1;
	float orbitFlipTimer = 0.0f;
	glm::vec2 home = { 0.0f, 0.0f };
	bool homeSet = false;
	glm::vec2 wanderGoal = { 0.0f, 0.0f };
	bool wandering = false;
	uint32_t randomState = 0x9E3779B9u;

	glm::vec2 dashStart = { 0.0f, 0.0f };
	glm::vec2 dashOffset = { 0.0f, 0.0f };
	float dashTime = 0.0f;
	float dashDuration = 0.0f;

	void StepMovement(float deltaTime);
	void TrackTarget(float deltaTime);
	void StepDash(float deltaTime);
	//Walks to the point at angle (radians) around the target, a step at a time along the circle
	void MoveAround(float angle, float radius);
	float AngleAroundTarget();
	//How far ahead round the circle a move aims, in radians
	float OrbitLead(float radius) const;
	bool IsOpen(const glm::vec2&);
	//Deterministic, so rewind replays the same spots
	float Random();
};
