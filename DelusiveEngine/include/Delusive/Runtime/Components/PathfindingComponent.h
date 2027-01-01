#pragma once
#include <Delusive/Runtime/Components/Component.h>
#include <glm/glm.hpp>
#include <vector>

class PathfindingSystem;

//Walks its agent around walls toward a goal. Scripts call MoveTo every tick with wherever
//they want to be; the route is only searched again when the goal moves or the way is blocked.
class PathfindingComponent : public Component {
public:
	PathfindingComponent(DelusiveInstance&);
	PathfindingComponent() = delete;

	const char* GetType() const override { return "PathfindingComponent"; }

	void RegisterProperties() override;
	void Update(float deltaTime) override;
	void SyncTick(TickState&) override;

	//Movement calls
	void MoveTo(const glm::vec2& goal);
	void MoveTo(const glm::vec2& goal, float speed);
	//Backs off up to distance from where it stands, turning along walls when cornered
	void MoveAway(const glm::vec2& threat, float distance);
	void Stop();

	//State
	bool HasArrived() const { return !moving; }
	bool IsMoving() const { return moving; }
	//False when the last search could only get close to the goal
	bool CanReach() const { return reachable; }
	//This tick's move as a unit vector, zero when standing still
	glm::vec2 GetMoveDirection() const { return moveDirection; }
	//Corners still ahead, the goal last
	const std::vector<glm::vec2>& GetPath() const { return path; }

	float GetSpeed() const { return speed; }
	void SetSpeed(float newSpeed) { speed = newSpeed; }
	//Wall clearance used for this agent; 0 in the property means sized from its Solid collider
	float GetRadius();

private:
	float speed = 3.0f;
	float arriveDistance = 0.1f;
	float radius = 0.0f;

	glm::vec2 goal{ 0.0f };
	glm::vec2 pathGoal{ 0.0f };
	bool moving = false;
	bool reachable = true;
	float repathTimer = 0.0f;
	glm::vec2 moveDirection{ 0.0f };
	std::vector<glm::vec2> path;

	PathfindingSystem* FetchSystem();
	void Repath(PathfindingSystem&, const glm::vec2& position);
};
