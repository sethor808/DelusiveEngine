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
#include <algorithm>
#include <cmath>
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

	if (!homeSet && owner) {
		home = Position();
		homeSet = true;
		//Each enemy wanders its own way
		randomState = static_cast<uint32_t>(UUID::Hash{}(owner->GetID())) | 1u;
	}
	orbitFlipTimer = std::max(orbitFlipTimer - deltaTime, 0.0f);

	TrackTarget(deltaTime);
	StepDash(deltaTime);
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
	tick.Sync(lastTargetPosition);
	tick.Sync(targetVelocity);
	tick.Sync(targetHeading);
	tick.Sync(trackingTarget);
	tick.Sync(orbitDirection);
	tick.Sync(orbitFlipTimer);
	tick.Sync(home);
	tick.Sync(homeSet);
	tick.Sync(wanderGoal);
	tick.Sync(wandering);
	tick.Sync(randomState);
	tick.Sync(dashStart);
	tick.Sync(dashOffset);
	tick.Sync(dashTime);
	tick.Sync(dashDuration);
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
	PathfindingSystem* system = GetPathfindingSystem();
	if (!system) return HasTarget();
	return HasTarget() && system->CanSee(Position(), TargetPosition());
}

glm::vec2 EnemyScript::PredictTargetPosition(float seconds) {
	return TargetPosition() + targetVelocity * seconds;
}

void EnemyScript::TrackTarget(float deltaTime) {
	Agent* target = Target();
	if (!target) {
		trackingTarget = false;
		return;
	}
	if (deltaTime <= 0.0f) return;

	const glm::vec2 position = target->GetTransform().position;
	if (trackingTarget) {
		targetVelocity = (position - lastTargetPosition) / deltaTime;
		if (glm::length(targetVelocity) > 0.1f) targetHeading = glm::normalize(targetVelocity);
	}
	lastTargetPosition = position;
	trackingTarget = true;
}

#pragma endregion

#pragma region Movement

void EnemyScript::MoveTo(const glm::vec2& goal) {
	MoveTo(goal, GetSpeed());
}

void EnemyScript::MoveTo(const glm::vec2& goal, float speed) {
	if (IsDashing()) return;
	if (PathfindingComponent* pathfinding = GetPathfinding()) {
		pathfinding->MoveTo(goal, speed);
		return;
	}
	moveGoal = goal;
	moveSpeed = speed;
	moving = true;
}

void EnemyScript::MoveAway(const glm::vec2& threat, float distance) {
	if (IsDashing()) return;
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
	dashTime = dashDuration;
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

#pragma region Moves

void EnemyScript::Chase(float stopDistance) {
	if (IsDashing() || !HasTarget()) return;
	if (DistanceToTarget() > stopDistance) MoveTo(TargetPosition());
	else Stop();
}

void EnemyScript::KeepDistance(float min, float max) {
	if (IsDashing() || !HasTarget()) return;

	const float distance = DistanceToTarget();
	if (distance < min) MoveAway(TargetPosition(), (min + max) * 0.5f - distance);
	else if (distance > max) MoveTo(TargetPosition());
	else Stop();
}

void EnemyScript::Orbit(float radius) {
	if (IsDashing() || !HasTarget()) return;

	const float current = AngleAroundTarget();
	const float ahead = current + orbitDirection * OrbitLead(radius);
	const glm::vec2 next = TargetPosition() + glm::vec2(std::cos(ahead), std::sin(ahead)) * radius;
	//Short wait before turning back again, so a corner doesn't make it jitter
	if (!IsOpen(next) && orbitFlipTimer <= 0.0f) {
		ReverseOrbit();
		orbitFlipTimer = 0.5f;
	}
	MoveAround(current + orbitDirection * OrbitLead(radius), radius);
}

void EnemyScript::ArcTo(const glm::vec2& goal, float bend) {
	if (IsDashing()) return;

	const glm::vec2 offset = goal - Position();
	const float distance = glm::length(offset);
	if (distance < 0.5f) {
		MoveTo(goal);
		return;
	}

	//Aims at a point off to the side of the halfway mark; it closes in as the enemy does
	const glm::vec2 direction = offset / distance;
	const glm::vec2 side(-direction.y, direction.x);
	const glm::vec2 bent = Position() + offset * 0.5f + side * (std::clamp(bend, -1.0f, 1.0f) * distance * 0.5f);
	MoveTo(IsOpen(bent) ? bent : goal);
}

void EnemyScript::Flank(float radius) {
	if (IsDashing() || !HasTarget()) return;
	MoveAround(std::atan2(-targetHeading.y, -targetHeading.x), radius);
}

void EnemyScript::Wander(float radius) {
	if (IsDashing()) return;

	if (!wandering || HasArrived()) {
		for (int i = 0; i < 4; ++i) {
			const float angle = Random() * 6.2831853f;
			const glm::vec2 spot = home + glm::vec2(std::cos(angle), std::sin(angle)) * (radius * std::sqrt(Random()));
			if (!IsOpen(spot)) continue;
			wanderGoal = spot;
			wandering = true;
			break;
		}
	}
	//Half speed - an idle stroll, not a chase
	if (wandering) MoveTo(wanderGoal, GetSpeed() * 0.5f);
}

void EnemyScript::Dash(const glm::vec2& direction, float distance, float seconds) {
	const float length = glm::length(direction);
	if (length < 0.0001f || !owner) return;

	if (PathfindingComponent* pathfinding = GetPathfinding()) pathfinding->Stop();
	moving = false;
	dashStart = Position();
	dashOffset = direction / length * distance;
	dashTime = 0.0f;
	dashDuration = std::max(seconds, DELUSIVE_TICK_SECONDS);
}

void EnemyScript::Lunge(float distance, float seconds) {
	Dash(DirectionToTarget(), distance, seconds);
}

void EnemyScript::StepDash(float deltaTime) {
	if (!IsDashing() || !owner) return;

	dashTime = std::min(dashTime + deltaTime, dashDuration);
	const float t = dashTime / dashDuration;
	const float eased = 1.0f - (1.0f - t) * (1.0f - t);
	const glm::vec2 next = dashStart + dashOffset * eased;
	if (!IsOpen(next)) {
		dashTime = dashDuration;
		return;
	}
	owner->GetTransform().position = next;
}

void EnemyScript::MoveAround(float angle, float radius) {
	const glm::vec2 centre = TargetPosition();
	const float current = AngleAroundTarget();
	const float lead = OrbitLead(radius);
	const float turn = std::clamp(std::remainder(angle - current, 6.2831853f), -lead, lead);
	//Walking the chord to a point ahead cuts inside the circle; aim a little wide to hold the radius
	const float wide = radius / std::cos(turn * 0.5f);
	const glm::vec2 step = centre + glm::vec2(std::cos(current + turn), std::sin(current + turn)) * wide;

	//Blocked on the circle - let pathing find its own way to the final spot
	if (IsOpen(step)) MoveTo(step);
	else MoveTo(centre + glm::vec2(std::cos(angle), std::sin(angle)) * radius);
}

float EnemyScript::AngleAroundTarget() {
	const glm::vec2 offset = Position() - TargetPosition();
	return glm::length(offset) > 0.0001f ? std::atan2(offset.y, offset.x) : 0.0f;
}

float EnemyScript::OrbitLead(float radius) const {
	return std::min(GetSpeed() * 0.25f / std::max(radius, 0.5f), 1.0f);
}

bool EnemyScript::IsOpen(const glm::vec2& point) {
	PathfindingSystem* system = GetPathfindingSystem();
	if (!system) return true;
	PathfindingComponent* pathfinding = GetPathfinding();
	return system->IsWalkable(point, pathfinding ? pathfinding->GetRadius() : 0.0f);
}

float EnemyScript::Random() {
	randomState ^= randomState << 13;
	randomState ^= randomState >> 17;
	randomState ^= randomState << 5;
	return static_cast<float>(randomState >> 8) / 16777216.0f;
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

bool EnemyScript::StartAttack(const std::string& name) {
	EnemyAgent* enemy = GetEnemy();
	return enemy && enemy->GetAttacks().Start(name);
}

void EnemyScript::FollowUp(DelusiveAttacks::Press press) {
	EnemyAgent* enemy = GetEnemy();
	if (enemy && enemy->GetAttacks().IsAttacking()) enemy->GetAttacks().Buffer(press);
}

bool EnemyScript::IsAttacking() const {
	EnemyAgent* enemy = GetEnemy();
	return enemy && enemy->GetAttacks().IsAttacking();
}

void EnemyScript::StopAttack() {
	if (EnemyAgent* enemy = GetEnemy()) enemy->GetAttacks().End();
}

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

PathfindingSystem* EnemyScript::GetPathfindingSystem() const {
	Scene* scene = owner ? owner->GetScene() : nullptr;
	return scene ? scene->GetSystem<PathfindingSystem>() : nullptr;
}
