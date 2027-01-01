#pragma once
#include <Delusive/Runtime/Scene/SceneSystem.h>
#include <glm/glm.hpp>
#include <utility>
#include <vector>

class ColliderRenderer;
struct WorldShape;

//Nav grid built from the Solid colliders of static agents (walls, props). It rebuilds itself
//whenever those move, resize or change, so there is nothing to bake. Everything outside the
//grid is open ground. Queries take a radius so one grid serves every enemy size.
class PathfindingSystem : public SceneSystem {
public:
	PathfindingSystem(DelusiveInstance&);

	void RegisterProperties() override;
	std::string GetType() const override { return "PathfindingSystem"; }

	void Update(float) override;
	void Draw(const glm::mat4&) override {}
	void Reset() override {}
	void DrawImGui() override;

	//Queries
	//Straight walkable line from one point to another, kept radius away from walls
	bool CanSee(const glm::vec2& from, const glm::vec2& to, float radius = 0.0f);
	bool IsWalkable(const glm::vec2&, float radius = 0.0f);
	//Corner points to walk through, ending at goal. If goal can't be reached it ends at the
	//closest reachable point instead; reached says which
	std::vector<glm::vec2> FindPath(const glm::vec2& start, const glm::vec2& goal, float radius = 0.0f, bool* reached = nullptr);
	//Movers share a few searches per tick so a crowd re-routing at once can't stall a frame
	bool SpendSearch();
	//Throws away the grid; the next query builds a new one
	void Rebuild() { built = false; }

	//Walls the grid sees plus every pathing agent's route
	void DrawDebug(const ColliderRenderer&, const glm::mat4&);

private:
	float cellSize = 0.25f;
	bool drawDebug = true;
	int searchesLeft = 0;

	bool built = false;
	glm::vec2 origin{ 0.0f };
	glm::ivec2 size{ 0 };
	//Per cell: distance from the cell's center to the nearest wall cell, 0 on walls
	std::vector<float> clearance;
	//Per radius asked for: 1 where a mover that size fits
	std::vector<std::pair<float, std::vector<char>>> openCells;
	//Bounds of every wall the grid was built from, to notice when they change
	std::vector<glm::vec4> wallKey;

	//Search scratch, reused between queries
	struct Step {
		float priority;
		int index;
	};
	std::vector<Step> frontier;
	std::vector<float> cost;
	std::vector<int> cameFrom;
	std::vector<int> visited;
	int searchID = 0;

	void EnsureGrid();
	void BuildGrid();
	std::vector<glm::vec4> CollectWalls(std::vector<WorldShape>* shapes = nullptr) const;
	bool InGrid(const glm::ivec2& cell) const { return cell.x >= 0 && cell.y >= 0 && cell.x < size.x && cell.y < size.y; }
	glm::ivec2 CellOf(const glm::vec2&) const;
	glm::vec2 CenterOf(const glm::ivec2&) const;
	bool CellWalkable(const glm::ivec2&, float radius) const;
	const std::vector<char>& OpenCells(float radius);
	void PushFrontier(float priority, int index);
	Step PopFrontier();
	glm::ivec2 NearestWalkableCell(const glm::ivec2&, float radius) const;
	void SmoothPath(std::vector<glm::vec2>&, const glm::vec2& start, float radius);
};
