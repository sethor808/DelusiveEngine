#include <Delusive/Runtime/Scene/PathfindingSystem.h>
#include <Delusive/Runtime/Scene/Scene.h>
#include <Delusive/Runtime/Agents/Agent.h>
#include <Delusive/Runtime/Components/ColliderComponent.h>
#include <Delusive/Runtime/Components/PathfindingComponent.h>
#include <Delusive/Runtime/Core/PhysicsSystem.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <Delusive/Internal/Rendering/ColliderRenderer.h>
#include <Delusive/Internal/Rendering/DelusiveRenderer.h>
#include <imgui/imgui.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>

namespace {
	//Open ground kept around the walls so routes can swing wide around them
	constexpr float GRID_MARGIN = 4.0f;
	constexpr int MAX_CELLS_PER_SIDE = 1024;
	constexpr float DIAGONAL = 1.41421356f;
	constexpr int SEARCHES_PER_TICK = 2;
	//Leaning on the heuristic searches far fewer cells; smoothing straightens what it costs
	constexpr float GREEDY = 1.3f;

	const glm::ivec2 DIRECTIONS[8] = {
		{ 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
		{ 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 }
	};

	bool CellTouches(const WorldShape& wall, const glm::vec2& cellMin, const glm::vec2& cellMax) {
		if (wall.shape != ShapeType::Circle) return true;
		const glm::vec2 closest = glm::clamp(wall.center, cellMin, cellMax);
		const glm::vec2 offset = wall.center - closest;
		return glm::dot(offset, offset) < wall.radius * wall.radius;
	}
}

PathfindingSystem::PathfindingSystem(DelusiveInstance& instance)
	: SceneSystem(instance) {
	name = "Pathfinding";
	RegisterProperties();
}

void PathfindingSystem::RegisterProperties() {
	SceneSystem::RegisterProperties();
	registry->Register("cellSize", &cellSize);
	registry->Register("drawDebug", &drawDebug);
	registry->Hide("id");
}

void PathfindingSystem::Update(float) {
	EnsureGrid();
	searchesLeft = SEARCHES_PER_TICK;
}

bool PathfindingSystem::SpendSearch() {
	if (searchesLeft <= 0) return false;
	--searchesLeft;
	return true;
}

void PathfindingSystem::DrawImGui() {
	registry->DrawImGui();
	ImGui::Text("Grid: %d x %d cells", size.x, size.y);
	ImGui::TextDisabled("Built from Solid colliders on static agents");
	if (ImGui::Button("Rebuild")) Rebuild();
}

#pragma region Grid

std::vector<glm::vec4> PathfindingSystem::CollectWalls(std::vector<WorldShape>* shapes) const {
	std::vector<glm::vec4> key;
	if (!scene) return key;

	for (auto& agent : scene->GetAgents()) {
		if (!agent->IsStatic()) continue;
		for (ColliderComponent* collider : agent->GetColliders()) {
			if (!collider->IsEnabled() || collider->GetColliderType() != ColliderType::Solid) continue;

			const WorldShape shape = PhysicsSystem::BuildShape(*collider);
			key.push_back({ shape.min, shape.max });
			if (shapes) shapes->push_back(shape);
		}
	}

	key.push_back({ cellSize, 0.0f, 0.0f, 0.0f });
	return key;
}

void PathfindingSystem::EnsureGrid() {
	if (!built || CollectWalls() != wallKey) BuildGrid();
}

void PathfindingSystem::BuildGrid() {
	std::vector<WorldShape> walls;
	wallKey = CollectWalls(&walls);
	built = true;
	size = { 0, 0 };
	clearance.clear();
	openCells.clear();
	if (walls.empty()) return;

	cellSize = std::max(cellSize, 0.05f);
	glm::vec2 low = walls[0].min, high = walls[0].max;
	for (const WorldShape& wall : walls) {
		low = glm::min(low, wall.min);
		high = glm::max(high, wall.max);
	}
	origin = low - glm::vec2(GRID_MARGIN);
	size = glm::ivec2(glm::ceil((high - low + glm::vec2(GRID_MARGIN * 2.0f)) / cellSize));
	if (size.x > MAX_CELLS_PER_SIDE || size.y > MAX_CELLS_PER_SIDE) {
		std::cerr << "[PathfindingSystem] Walls span too far for cell size " << cellSize << "; raise cellSize" << std::endl;
		size = glm::min(size, glm::ivec2(MAX_CELLS_PER_SIDE));
	}

	const float open = std::numeric_limits<float>::max();
	clearance.assign(static_cast<size_t>(size.x) * size.y, open);

	//Mark every cell a wall overlaps; lines are walked in short steps
	const float edge = cellSize * 0.01f;
	for (const WorldShape& wall : walls) {
		if (wall.shape == ShapeType::Line) {
			const float length = glm::length(wall.end - wall.center);
			const int steps = static_cast<int>(length / (cellSize * 0.25f)) + 1;
			for (int i = 0; i <= steps; ++i) {
				const glm::ivec2 cell = CellOf(glm::mix(wall.center, wall.end, static_cast<float>(i) / steps));
				if (InGrid(cell)) clearance[cell.y * size.x + cell.x] = 0.0f;
			}
			continue;
		}

		const glm::ivec2 first = glm::max(CellOf(wall.min + edge), glm::ivec2(0));
		const glm::ivec2 last = glm::min(CellOf(wall.max - edge), size - 1);
		for (int y = first.y; y <= last.y; ++y) {
			for (int x = first.x; x <= last.x; ++x) {
				const glm::vec2 cellMin = origin + glm::vec2(x, y) * cellSize;
				if (CellTouches(wall, cellMin, cellMin + cellSize)) clearance[y * size.x + x] = 0.0f;
			}
		}
	}

	//Distance to the nearest wall cell: one pass down the grid, one pass back up
	const float diagonal = cellSize * DIAGONAL;
	auto relax = [&](int x, int y, int dx, int dy, float step) {
		const glm::ivec2 n = { x + dx, y + dy };
		if (!InGrid(n)) return;
		float& here = clearance[y * size.x + x];
		const float there = clearance[n.y * size.x + n.x];
		if (there != open) here = std::min(here, there + step);
	};
	for (int y = 0; y < size.y; ++y) {
		for (int x = 0; x < size.x; ++x) {
			relax(x, y, -1, 0, cellSize);
			relax(x, y, 0, -1, cellSize);
			relax(x, y, -1, -1, diagonal);
			relax(x, y, 1, -1, diagonal);
		}
	}
	for (int y = size.y - 1; y >= 0; --y) {
		for (int x = size.x - 1; x >= 0; --x) {
			relax(x, y, 1, 0, cellSize);
			relax(x, y, 0, 1, cellSize);
			relax(x, y, 1, 1, diagonal);
			relax(x, y, -1, 1, diagonal);
		}
	}
}

glm::ivec2 PathfindingSystem::CellOf(const glm::vec2& position) const {
	return glm::ivec2(glm::floor((position - origin) / cellSize));
}

glm::vec2 PathfindingSystem::CenterOf(const glm::ivec2& cell) const {
	return origin + (glm::vec2(cell) + 0.5f) * cellSize;
}

//The wall can reach the near edge of its cell, so half a cell comes off the distance.
//OpenCells holds the same answer for a whole grid
bool PathfindingSystem::CellWalkable(const glm::ivec2& cell, float radius) const {
	if (!InGrid(cell)) return true;
	return clearance[cell.y * size.x + cell.x] - cellSize * 0.5f >= radius;
}

glm::ivec2 PathfindingSystem::NearestWalkableCell(const glm::ivec2& cell, float radius) const {
	const glm::ivec2 start = glm::clamp(cell, glm::ivec2(0), size - 1);
	if (CellWalkable(start, radius)) return start;

	const int reach = static_cast<int>(std::ceil((radius + 1.0f) / cellSize)) + 1;
	for (int ring = 1; ring <= reach; ++ring) {
		for (int y = -ring; y <= ring; ++y) {
			for (int x = -ring; x <= ring; ++x) {
				if (std::abs(x) != ring && std::abs(y) != ring) continue;
				const glm::ivec2 n = start + glm::ivec2(x, y);
				if (InGrid(n) && CellWalkable(n, radius)) return n;
			}
		}
	}
	return start;
}

#pragma endregion

#pragma region Queries

bool PathfindingSystem::IsWalkable(const glm::vec2& position, float radius) {
	if (!built) BuildGrid();
	return CellWalkable(CellOf(position), radius);
}

bool PathfindingSystem::CanSee(const glm::vec2& from, const glm::vec2& to, float radius) {
	if (!built) BuildGrid();
	if (size.x == 0) return true;

	const std::vector<char>& open = OpenCells(radius);
	const glm::vec2 a = (from - origin) / cellSize;
	const glm::vec2 b = (to - origin) / cellSize;
	const int steps = static_cast<int>(glm::length(b - a) * 2.0f) + 1;
	for (int i = 0; i <= steps; ++i) {
		const float t = static_cast<float>(i) / steps;
		const int x = static_cast<int>(std::floor(a.x + (b.x - a.x) * t));
		const int y = static_cast<int>(std::floor(a.y + (b.y - a.y) * t));
		if (x >= 0 && y >= 0 && x < size.x && y < size.y && !open[y * size.x + x]) return false;
	}
	return true;
}

std::vector<glm::vec2> PathfindingSystem::FindPath(const glm::vec2& start, const glm::vec2& goal, float radius, bool* reached) {
	if (reached) *reached = true;
	if (CanSee(start, goal, radius)) return { goal };

	//A goal hugging a wall is swapped for the nearest spot this mover fits
	const glm::ivec2 from = NearestWalkableCell(CellOf(start), radius);
	const glm::ivec2 goalCell = glm::clamp(CellOf(goal), glm::ivec2(0), size - 1);
	const glm::ivec2 to = NearestWalkableCell(goalCell, radius);
	const std::vector<char>& open = OpenCells(radius);
	const int width = size.x;
	const int count = width * size.y;
	const int startIndex = from.y * width + from.x;
	const int goalIndex = to.y * width + to.x;

	if (static_cast<int>(visited.size()) != count) {
		cost.assign(count, 0.0f);
		cameFrom.assign(count, -1);
		visited.assign(count, 0);
		searchID = 0;
	}
	++searchID;

	//Octile distance in world units like the step costs
	auto heuristic = [&](int x, int y) {
		const float dx = static_cast<float>(std::abs(to.x - x));
		const float dy = static_cast<float>(std::abs(to.y - y));
		return (std::max(dx, dy) + (DIAGONAL - 1.0f) * std::min(dx, dy)) * cellSize;
	};
	//Squared, in cells, from a cell's center to the real goal
	const glm::vec2 goalInCells = (goal - origin) / cellSize - 0.5f;
	auto distanceToGoal = [&](int x, int y) {
		const float dx = x - goalInCells.x, dy = y - goalInCells.y;
		return dx * dx + dy * dy;
	};

	frontier.clear();
	cost[startIndex] = 0.0f;
	cameFrom[startIndex] = -1;
	visited[startIndex] = searchID;
	PushFrontier(heuristic(from.x, from.y), startIndex);

	//When the goal can't be reached, head for the closest cell that can.
	//Only a clearly closer cell wins, so a near spot isn't traded for an equal one far round
	int best = startIndex;
	float bestDistance = distanceToGoal(from.x, from.y);

	while (!frontier.empty()) {
		const Step top = PopFrontier();
		const float priority = top.priority;
		const int index = top.index;
		if (index == goalIndex) {
			best = goalIndex;
			break;
		}
		const int x = index % width, y = index / width;
		if (priority > cost[index] + heuristic(x, y) + 0.0001f) continue;

		for (int d = 0; d < 8; ++d) {
			const int nx = x + DIRECTIONS[d].x, ny = y + DIRECTIONS[d].y;
			if (nx < 0 || ny < 0 || nx >= width || ny >= size.y) continue;
			const int nIndex = ny * width + nx;
			if (!open[nIndex]) continue;
			//No cutting corners: a diagonal needs both sides open
			if (d >= 4 && (!open[y * width + nx] || !open[ny * width + x])) continue;

			const float newCost = cost[index] + (d >= 4 ? DIAGONAL : 1.0f) * cellSize;
			if (visited[nIndex] == searchID && newCost >= cost[nIndex]) continue;

			visited[nIndex] = searchID;
			cost[nIndex] = newCost;
			cameFrom[nIndex] = index;
			PushFrontier(newCost + heuristic(nx, ny), nIndex);

			const float distance = distanceToGoal(nx, ny);
			if (distance < bestDistance - 1.0f) {
				bestDistance = distance;
				best = nIndex;
			}
		}
	}

	const bool found = best == goalIndex && to == goalCell && open[goalIndex];
	if (reached) *reached = found;

	std::vector<glm::vec2> path;
	for (int i = best; i != -1; i = cameFrom[i]) {
		path.push_back(CenterOf({ i % width, i / width }));
	}
	std::reverse(path.begin(), path.end());
	if (found) path.back() = goal;

	SmoothPath(path, start, radius);
	return path;
}

//A hand-kept min-heap: std::priority_queue is many times slower in Debug builds
void PathfindingSystem::PushFrontier(float priority, int index) {
	frontier.push_back({ priority, index });
	Step* heap = frontier.data();
	size_t child = frontier.size() - 1;
	while (child > 0) {
		const size_t parent = (child - 1) / 2;
		if (heap[parent].priority <= heap[child].priority) break;
		std::swap(heap[parent], heap[child]);
		child = parent;
	}
}

PathfindingSystem::Step PathfindingSystem::PopFrontier() {
	Step* heap = frontier.data();
	const Step top = heap[0];
	const size_t count = frontier.size() - 1;
	heap[0] = heap[count];
	frontier.pop_back();

	size_t parent = 0;
	while (true) {
		const size_t left = parent * 2 + 1;
		if (left >= count) break;
		const size_t right = left + 1;
		const size_t child = right < count && heap[right].priority < heap[left].priority ? right : left;
		if (heap[parent].priority <= heap[child].priority) break;
		std::swap(heap[parent], heap[child]);
		parent = child;
	}
	return top;
}

const std::vector<char>& PathfindingSystem::OpenCells(float radius) {
	for (const auto& [cached, cells] : openCells) {
		if (cached == radius) return cells;
	}

	//Only a handful of enemy sizes are expected; start over if that's wrong
	if (openCells.size() >= 8) openCells.clear();
	std::vector<char> cells(clearance.size());
	const float needed = radius + cellSize * 0.5f;
	for (size_t i = 0; i < cells.size(); ++i) cells[i] = clearance[i] >= needed;
	openCells.emplace_back(radius, std::move(cells));
	return openCells.back().second;
}

//Keeps only the corners: from each point, skip ahead to the farthest point still in sight
void PathfindingSystem::SmoothPath(std::vector<glm::vec2>& path, const glm::vec2& start, float radius) {
	std::vector<glm::vec2> corners;
	glm::vec2 anchor = start;
	size_t i = 0;
	while (i < path.size()) {
		size_t next = i;
		while (next + 1 < path.size() && CanSee(anchor, path[next + 1], radius)) ++next;
		corners.push_back(path[next]);
		anchor = path[next];
		i = next + 1;
	}
	path = std::move(corners);
}

#pragma endregion

void PathfindingSystem::DrawDebug(const ColliderRenderer& renderer, const glm::mat4& projection) {
	if (!drawDebug || !scene) return;
	EnsureGrid();
	//Sprites wait in a batch; drawing them now puts the overlay on top
	instance.renderer.Flush();

	//Outline of the cells the grid treats as wall
	std::vector<glm::vec2> lines;
	auto isWall = [&](int x, int y) {
		return InGrid({ x, y }) && clearance[y * size.x + x] == 0.0f;
	};
	for (int y = 0; y < size.y; ++y) {
		for (int x = 0; x < size.x; ++x) {
			if (!isWall(x, y)) continue;
			const glm::vec2 low = origin + glm::vec2(x, y) * cellSize;
			const glm::vec2 high = low + cellSize;
			if (!isWall(x - 1, y)) lines.insert(lines.end(), { low, { low.x, high.y } });
			if (!isWall(x + 1, y)) lines.insert(lines.end(), { { high.x, low.y }, high });
			if (!isWall(x, y - 1)) lines.insert(lines.end(), { low, { high.x, low.y } });
			if (!isWall(x, y + 1)) lines.insert(lines.end(), { { low.x, high.y }, high });
		}
	}
	if (!lines.empty()) renderer.DrawLines(lines, GL_LINES, { 1.0f, 0.5f, 0.0f, 0.6f }, projection);

	//Each mover's remaining route
	for (auto& agent : scene->GetAgents()) {
		const PathfindingComponent* mover = agent->GetComponent<PathfindingComponent>();
		if (!mover || mover->GetPath().empty()) continue;

		lines.clear();
		lines.push_back(agent->GetTransform().position);
		lines.insert(lines.end(), mover->GetPath().begin(), mover->GetPath().end());
		renderer.DrawLines(lines, GL_LINE_STRIP, { 0.2f, 1.0f, 0.4f, 0.9f }, projection);
	}
}
