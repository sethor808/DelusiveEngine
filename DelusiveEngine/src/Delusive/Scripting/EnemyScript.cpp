#include <Delusive/Scripting/EnemyScript.h>
#include <Delusive/Runtime/Agents/EnemyAgent.h>
#include <Delusive/Runtime/Scene/Scene.h>
#include <Delusive/Runtime/Components/AnimatorComponent.h>
#include <Delusive/Runtime/Components/ScriptComponent.h>
#include <Delusive/Runtime/Components/PathfindingComponent.h>
#include <Delusive/Runtime/Scene/PathfindingSystem.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <Delusive/Runtime/Core/TickState.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <cstdio>
#include <iostream>

EnemyScript::EnemyScript() {
	//Speed comes from the enemy's moveSpeed
	registry->Hide("movementSpeed");
}

void EnemyScript::Update(float deltaTime) {
	BehaviourScript::Update(deltaTime);

	//A state set last tick starts now, with its timer at zero
	stateStarted = stateEntered;
	if (stateEntered) stateEntered = false;
	else stateTime += deltaTime;

	StepMovement(deltaTime);
}

void EnemyScript::SyncTick(TickState& tick) {
	BehaviourScript::SyncTick(tick);
	tick.Sync(state);
	tick.Sync(stateTime);
	tick.Sync(stateStarted);
	tick.Sync(stateEntered);
	tick.Sync(moveGoal);
	tick.Sync(moveDirection);
	tick.Sync(moveSpeed);
	tick.Sync(moving);
}

std::string EnemyScript::GetDebugLabel() const {
	const char* name = StateName(state);
	char label[64];
	if (name) std::snprintf(label, sizeof(label), "%s %.1fs", name, stateTime);
	else std::snprintf(label, sizeof(label), "State %d %.1fs", state, stateTime);
	return label;
}

#pragma region Target

Agent* EnemyScript::Target() {
	if (Agent* set = GetTarget()) return set;
	Scene* scene = owner ? owner->GetScene() : nullptr;
	return scene ? scene->FetchPlayerRaw() : nullptr;
}

glm::vec2 EnemyScript::Position() const {
	return owner ? owner->GetTransform().position : glm::vec2(0.0f);
}

glm::vec2 EnemyScript::TargetPosition() {
	Agent* target = Target();
	return target ? target->GetTransform().position : Position();
}

float EnemyScript::DistanceToTarget() {
	return glm::length(TargetPosition() - Position());
}

glm::vec2 EnemyScript::DirectionToTarget() {
	const glm::vec2 offset = TargetPosition() - Position();
	const float distance = glm::length(offset);
	return distance > 0.0001f ? offset / distance : glm::vec2(0.0f);
}

bool EnemyScript::CanSeeTarget() {
	Scene* scene = owner ? owner->GetScene() : nullptr;
	PathfindingSystem* system = scene ? scene->GetSystem<PathfindingSystem>() : nullptr;
	if (!system) return HasTarget();
	return HasTarget() && system->CanSee(Position(), TargetPosition());
}

#pragma endregion

#pragma region Movement

void EnemyScript::MoveTo(const glm::vec2& goal) {
	MoveTo(goal, GetSpeed());
}

void EnemyScript::MoveTo(const glm::vec2& goal, float speed) {
	if (PathfindingComponent* pathfinding = GetPathfinding()) {
		pathfinding->MoveTo(goal, speed);
		return;
	}
	moveGoal = goal;
	moveSpeed = speed;
	moving = true;
}

void EnemyScript::MoveAway(const glm::vec2& threat, float distance) {
	if (PathfindingComponent* pathfinding = GetPathfinding()) {
		pathfinding->SetSpeed(GetSpeed());
		pathfinding->MoveAway(threat, distance);
		return;
	}
	glm::vec2 away = Position() - threat;
	const float length = glm::length(away);
	away = length > 0.0001f ? away / length : glm::vec2(1.0f, 0.0f);
	MoveTo(Position() + away * distance);
}

void EnemyScript::Stop() {
	if (PathfindingComponent* pathfinding = GetPathfinding()) pathfinding->Stop();
	moving = false;
}

bool EnemyScript::HasArrived() const {
	if (PathfindingComponent* pathfinding = GetPathfinding()) return pathfinding->HasArrived();
	return !moving;
}

glm::vec2 EnemyScript::GetMoveDirection() const {
	if (PathfindingComponent* pathfinding = GetPathfinding()) return pathfinding->GetMoveDirection();
	return moveDirection;
}

float EnemyScript::GetSpeed() const {
	if (EnemyAgent* enemy = GetEnemy()) return enemy->GetMoveSpeed();
	return movementSpeed;
}

void EnemyScript::StepMovement(float deltaTime) {
	moveDirection = glm::vec2(0.0f);
	if (!moving || !owner) return;

	glm::vec2& position = owner->GetTransform().position;
	const glm::vec2 offset = moveGoal - position;
	const float distance = glm::length(offset);
	const float step = moveSpeed * deltaTime;
	if (distance <= step) {
		position = moveGoal;
		moving = false;
		return;
	}
	moveDirection = offset / distance;
	position += moveDirection * step;
}

#pragma endregion

#pragma region States

void EnemyScript::SetState(int newState) {
	state = newState;
	stateTime = 0.0f;
	stateEntered = true;
}

#pragma endregion

#pragma region Animation

bool EnemyScript::Pose(const std::string& branch) {
	AnimatorComponent* animator = GetAnimator();
	return animator && animator->PlayBranch(branch);
}

bool EnemyScript::Trigger(const std::string& flag) {
	AnimatorComponent* animator = GetAnimator();
	return animator && animator->Trigger(flag);
}

bool EnemyScript::SetFlag(const std::string& flag, bool value) {
	AnimatorComponent* animator = GetAnimator();
	return animator && animator->SetFlag(flag, value);
}

#pragma endregion

#pragma region Combat

void EnemyScript::HitAround(float radius, int damage) {
	if (owner) owner->HitAround(radius, damage);
}

Agent* EnemyScript::Spawn(const std::string& agent, const glm::vec2& position) {
	Scene* scene = owner ? owner->GetScene() : nullptr;
	if (!scene) return nullptr;

	Agent* spawned = scene->FindAgentByUUID(scene->SpawnAgent(std::string(AGENT_PATH) + agent + AGENT_EXT, position));
	if (!spawned) {
		std::cerr << "[EnemyScript] Could not spawn agent: " << agent << std::endl;
		return nullptr;
	}

	if (Agent* target = Target()) {
		for (ScriptComponent* script : spawned->GetComponentsOfType<ScriptComponent>()) script->SetTarget(target);
	}
	return spawned;
}

void EnemyScript::Die() {
	if (!owner || owner->IsDestroyed()) return;
	OnDeath();
	owner->Destroy();
}

#pragma endregion

EnemyAgent* EnemyScript::GetEnemy() const {
	return dynamic_cast<EnemyAgent*>(owner.get());
}

AnimatorComponent* EnemyScript::GetAnimator() const {
	return owner ? owner->GetComponent<AnimatorComponent>() : nullptr;
}

PathfindingComponent* EnemyScript::GetPathfinding() const {
	return owner ? owner->GetComponent<PathfindingComponent>() : nullptr;
}
