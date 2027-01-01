#pragma once
#include <Delusive/Runtime/Agents/Agent.h>
#include <Delusive/Runtime/Core/DelusiveInstance.h>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <algorithm>

class CameraAgent : public Agent {
public:
	CameraAgent(DelusiveInstance&);
	CameraAgent() = delete;

	void Update(float) override {}
	void Draw(const glm::mat4&) const override {}
	void DrawImGui() override;
	std::string GetType() const override;
	void RegisterProperties() override;
	void SyncTick(TickState&) override;

	//Runs after the world moves each tick, so hit stop and pause hold the view still
	void UpdateView(float);
	void HandleInput(const glm::vec2&, bool, float);
	//Overrides the player as the follow target; nullptr goes back to the player
	void Follow(Agent*);
	void SetZoom(float);
	float GetZoom() const;
	//Where the view is centred, on top of the agent's position
	void SetPan(const glm::vec2& pan) { panOffset = pan; }
	glm::vec2 GetPan() const { return panOffset; }
	glm::vec2 GetCentre() const;
	//Shows the centre this far off the middle of the screen (-1 to 1, y up), for when panels cover part of it
	void SetScreenOffset(const glm::vec2& offset) { screenOffset = offset; }
	//Half the visible area in world units at the current window size and zoom
	glm::vec2 GetHalfExtents() const;

	bool HasBounds() const { return useBounds; }
	glm::vec2 GetBoundsMin() const { return glm::min(boundsMin, boundsMax); }
	glm::vec2 GetBoundsMax() const { return glm::max(boundsMin, boundsMax); }

	void SetViewport(int, int);
	glm::mat4 GetViewProjection(int, int) const;
private:
	float zoom = 1.0f;
	glm::vec2 panOffset = glm::vec2(0.0f);
	glm::vec2 screenOffset = glm::vec2(0.0f);
	Agent* followTarget = nullptr;

	//Follow settings, authored per scene
	bool followPlayer = true;
	float followSpeed = 8.0f;
	glm::vec2 deadzone = { 0.75f, 0.5f };
	float lookahead = 0.4f;
	float lookaheadMax = 2.0f;
	float lookaheadSpeed = 4.0f;
	bool pixelSnap = true;
	bool useBounds = false;
	glm::vec2 boundsMin = { -10.0f, -6.0f };
	glm::vec2 boundsMax = { 10.0f, 6.0f };

	//Runtime follow state
	const Agent* tracked = nullptr;
	glm::vec2 goal = glm::vec2(0.0f);
	glm::vec2 lookOffset = glm::vec2(0.0f);
	glm::vec2 lastTargetPos = glm::vec2(0.0f);
	glm::ivec2 viewport = { 1280, 720 };

	bool dragging = false;
	glm::vec2 lastMousePos = glm::vec2(0.0f);

	glm::vec2 ClampToBounds(const glm::vec2&) const;
};
