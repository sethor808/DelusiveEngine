#include <Delusive/Runtime/Components/PathfindingComponent.h>
#include <Delusive/Runtime/Components/ColliderComponent.h>
#include <Delusive/Runtime/Scene/PathfindingSystem.h>
#include <Delusive/Runtime/Scene/Scene.h>
#include <Delusive/Runtime/Agents/Agent.h>
#include <Delusive/Runtime/Core/PhysicsSystem.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <Delusive/Runtime/Core/TickState.h>
#include <algorithm>
#include <cmath>

namespace {
	//While the way is blocked, the route is searched again this often or when the goal moves this far
	constexpr float REPATH_INTERVAL = 0.25f;
	constexpr float REPATH_DISTANCE = 2.0f;
}

PathfindingComponent::PathfindingComponent(DelusiveInstance& instance)
	: Component(instance) {
	name = "Pathfinding";
	RegisterProperties();
}

void PathfindingComponent::RegisterProperties() {
	Component::RegisterProperties();
	registry->Register("speed", &speed);
	registry->Register("arriveDistance", &arriveDistance);
	registry->Register("radius", &radius);
}

#pragma region Movement calls

void PathfindingComponent::MoveTo(const glm::vec2& target) {
	goal = target;
	moving = owner && glm::length(goal - owner->GetTransform().position) > arriveDistance;
	if (!moving) path.clear();
}

void PathfindingComponent::MoveTo(const glm::vec2& target, float newSpeed) {
	speed = newSpeed;
	MoveTo(target);
}

void PathfindingComponent::MoveAway(const glm::vec2& threat, float distance) {
	if (!owner) return;

	const glm::vec2 position = owner->GetTransform().position;
	glm::vec2 away = position - threat;
	const float length = glm::length(away);
	away = length > 0.0001f ? away / length : glm::vec2(1.0f, 0.0f);

	//Of the open spots around it, take the one that ends up farthest from the threat
	PathfindingSystem* nav = FetchSystem();
	const float clearance = GetRadius();
	glm::vec2 best = position + away * distance;
	float bestDistance = -1.0f;
	for (float reach : { distance, distance * 0.5f }) {
		for (float angle : { 0.0f, 30.0f, -30.0f, 60.0f, -60.0f, 90.0f, -90.0f, 135.0f, -135.0f }) {
			const float turn = glm::radians(angle);
			const glm::vec2 dir = { away.x * std::cos(turn) - away.y * std::sin(turn), away.x * std::sin(turn) + away.y * std::cos(turn) };
			const glm::vec2 candidate = position + dir * reach;
			const float fromThreat = glm::length(candidate - threat);
			if (fromThreat <= bestDistance || (nav && !nav->CanSee(position, candidate, clearance))) continue;
			best = candidate;
			bestDistance = fromThreat;
		}
	}

	//Boxed in on every side: the search gets as far back as the walls allow
	MoveTo(best);
}

void PathfindingComponent::Stop() {
	moving = false;
	path.clear();
	moveDirection = { 0.0f, 0.0f };
}

#pragma endregion

float PathfindingComponent::GetRadius() {
	if (radius > 0.0f || !owner) return radius;

	float size = 0.0f;
	for (ColliderComponent* collider : owner->GetColliders()) {
		if (!collider->IsEnabled() || collider->GetColliderType() != ColliderType::Solid) continue;
		const WorldShape shape = PhysicsSystem::BuildShape(*collider);
		const glm::vec2 half = (shape.max - shape.min) * 0.5f;
		size = std::max(size, std::max(half.x, half.y));
	}
	return size;
}

PathfindingSystem* PathfindingComponent::FetchSystem() {
	Scene* scene = owner ? owner->GetScene() : nullptr;
	if (!scene) return nullptr;

	for (auto& sys : scene->GetSystems()) {
		if (auto* nav = dynamic_cast<PathfindingSystem*>(sys.get())) return nav;
	}

	//A scene with movers gets a grid without anyone having to add one
	if (editorMode) return nullptr;
	auto nav = std::make_unique<PathfindingSystem>(instance);
	PathfindingSystem* added = nav.get();
	scene->AddSystem(std::move(nav));
	return added;
}

void PathfindingComponent::Repath(PathfindingSystem& nav, const glm::vec2& position) {
	path = nav.FindPath(position, goal, GetRadius(), &reachable);
	pathGoal = goal;
	repathTimer = REPATH_INTERVAL;
}

void PathfindingComponent::Update(float deltaTime) {
	moveDirection = { 0.0f, 0.0f };
	if (!IsEnabled() || !owner || !moving) return;

	glm::vec2& position = owner->GetTransform().position;
	if (glm::length(goal - position) <= arriveDistance) {
		Stop();
		return;
	}

	//An open line to the goal is walked straight; only a blocked one searches
	repathTimer -= deltaTime;
	if (PathfindingSystem* nav = FetchSystem()) {
		if (nav->CanSee(position, goal, GetRadius())) {
			path.assign(1, goal);
			pathGoal = goal;
			reachable = true;
		}
		else if (path.empty() || repathTimer <= 0.0f || glm::length(goal - pathGoal) > REPATH_DISTANCE) {
			if (nav->SpendSearch()) Repath(*nav, position);
			//Heads straight for the goal until a search is free
			else if (path.empty()) path.assign(1, goal);
		}
	}
	else {
		path.assign(1, goal);
	}

	//Spend this tick's distance along the corners, carrying leftovers round each one
	const glm::vec2 start = position;
	float step = speed * deltaTime;
	while (step > 0.0f && !path.empty()) {
		const glm::vec2 toCorner = path.front() - position;
		const float distance = glm::length(toCorner);
		if (distance <= step) {
			position = path.front();
			step -= distance;
			path.erase(path.begin());
		}
		else {
			position += toCorner / distance * step;
			step = 0.0f;
		}
	}

	const glm::vec2 moved = position - start;
	if (glm::length(moved) > 0.0001f) moveDirection = glm::normalize(moved);
	if (path.empty() && reachable) moving = false;
}

void PathfindingComponent::SyncTick(TickState& state) {
	Component::SyncTick(state);
	state.Sync(goal);
	state.Sync(pathGoal);
	state.Sync(moving);
	state.Sync(reachable);
	state.Sync(repathTimer);
	state.Sync(moveDirection);
	state.Sync(path);
	state.Sync(speed);
}
