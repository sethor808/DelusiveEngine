#include <Delusive/Runtime/Agents/CameraAgent.h>
#include <Delusive/Runtime/Core/DelusiveCoreIncludes.h>
#include <Delusive/Runtime/Scene/Scene.h>
#include <Delusive/Runtime/Agents/PlayerAgent.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Runtime/Core/TickState.h>
#include <imgui/imgui.h>
#include <cmath>

namespace {
	//Frame-rate independent share of the remaining distance to close this tick
	float Ease(float rate, float deltaTime) {
		return 1.0f - std::exp(-rate * deltaTime);
	}
}

CameraAgent::CameraAgent(DelusiveInstance& instance)
	: Agent(instance)
{
	SetName("New Camera");

	RegisterProperties();
}

std::string CameraAgent::GetType() const{
	return "CameraAgent";
}

void CameraAgent::RegisterProperties() {
	Agent::RegisterProperties();
	//panOffset is runtime dragging, not authored, so it is not saved
	registry->Register("zoom", &zoom);
	registry->Register("followPlayer", &followPlayer);
	registry->Register("followSpeed", &followSpeed);
	registry->Register("deadzone", &deadzone);
	registry->Register("lookahead", &lookahead);
	registry->Register("lookaheadMax", &lookaheadMax);
	registry->Register("lookaheadSpeed", &lookaheadSpeed);
	registry->Register("pixelSnap", &pixelSnap);
	registry->Register("useBounds", &useBounds);
	registry->Register("boundsMin", &boundsMin);
	registry->Register("boundsMax", &boundsMax);
}

void CameraAgent::SyncTick(TickState& state) {
	Agent::SyncTick(state);
	state.Sync(panOffset);
	state.Sync(followTarget);
	state.Sync(tracked);
	state.Sync(goal);
	state.Sync(lookOffset);
	state.Sync(lastTargetPos);
}

void CameraAgent::UpdateView(float deltaTime) {
	Agent* target = followTarget;
	if (!target && followPlayer && sceneLink) target = sceneLink->FetchPlayer();
	if (!target) {
		tracked = nullptr;
		return;
	}

	const glm::vec2 targetPos = target->GetTransform().position;
	//Play starts on the target; a new target keeps the view and eases over
	if (!tracked) {
		lookOffset = glm::vec2(0.0f);
		goal = ClampToBounds(targetPos);
		panOffset = goal - GetTransform().position;
	}
	if (target != tracked) lastTargetPos = targetPos;
	tracked = target;

	//Lead toward where the target is heading, capped so a dodge doesn't throw the view
	glm::vec2 lead = (targetPos - lastTargetPos) / deltaTime * lookahead;
	lastTargetPos = targetPos;
	const float leadLength = glm::length(lead);
	if (leadLength > lookaheadMax) lead *= lookaheadMax / leadLength;
	lookOffset += (lead - lookOffset) * Ease(lookaheadSpeed, deltaTime);

	//The goal only moves once the focus leaves the deadzone around it
	const glm::vec2 focus = targetPos + lookOffset;
	goal = ClampToBounds(glm::clamp(goal, focus - deadzone, focus + deadzone));

	const glm::vec2 centre = GetCentre();
	panOffset = centre + (goal - centre) * Ease(followSpeed, deltaTime) - GetTransform().position;
}

void CameraAgent::DrawImGui() {
	bool changed = false;

	ImGui::Text("Transform");
	ImGui::Text("Position: ");
	ImGui::SameLine();
	glm::vec2 pos = panOffset;
	if (ImGui::DragFloat2("##position", glm::value_ptr(pos), 1.0f)) {
		panOffset = pos;
	}
}

void CameraAgent::HandleInput(const glm::vec2& mousePos, bool middleMouseDown, float scrollDelta) {
	if (middleMouseDown) {
		if (!dragging) {
			dragging = true;
			lastMousePos = mousePos;
		}
		else {
			glm::vec2 delta = (lastMousePos - mousePos);
			delta.y = -delta.y;  // Flip Y

			panOffset += delta / (DELUSIVE_PIXEL_SCALE * zoom);
			lastMousePos = mousePos;
		}
	}
	else {
		dragging = false;
	}

	if (scrollDelta != 0.0f) {
		//Wheel up zooms in, as in the animator
		zoom *= (scrollDelta > 0) ? 1.1f : 0.9f;
		zoom = std::clamp(zoom, 0.1f, 10.0f);
	}
}

void CameraAgent::Follow(Agent* target) {
	followTarget = target;
}

glm::vec2 CameraAgent::GetCentre() const {
	return GetTransform().position + panOffset;
}

glm::vec2 CameraAgent::GetHalfExtents() const {
	return glm::vec2(viewport) / (2.0f * DELUSIVE_PIXEL_SCALE * zoom);
}

void CameraAgent::SetViewport(int width, int height) {
	viewport = { width, height };
}

glm::vec2 CameraAgent::ClampToBounds(const glm::vec2& centre) const {
	if (!useBounds) return centre;

	const glm::vec2 min = GetBoundsMin();
	const glm::vec2 max = GetBoundsMax();
	const glm::vec2 half = GetHalfExtents();
	glm::vec2 clamped = centre;
	for (int i = 0; i < 2; ++i) {
		//Bounds smaller than the view centre on the bounds
		if (max[i] - min[i] <= half[i] * 2.0f) clamped[i] = (min[i] + max[i]) * 0.5f;
		else clamped[i] = std::clamp(centre[i], min[i] + half[i], max[i] - half[i]);
	}
	return clamped;
}

void CameraAgent::SetZoom(float z) {
	zoom = std::clamp(z, 0.1f, 10.0f);
}

float CameraAgent::GetZoom() const {
	return zoom;
}

glm::mat4 CameraAgent::GetViewProjection(int width, int height) const {
	float pixelsPerUnit = DELUSIVE_PIXEL_SCALE * zoom;
	float halfWidthUnits = width / (2.0f * pixelsPerUnit);
	float halfHeightUnits = height / (2.0f * pixelsPerUnit);

	//Whole screen pixels keep sprites from shimmering while the view moves
	glm::vec2 centre = GetCentre() - screenOffset * glm::vec2(halfWidthUnits, halfHeightUnits);
	if (pixelSnap) centre = glm::round(centre * pixelsPerUnit) / pixelsPerUnit;

	return glm::ortho(
		-halfWidthUnits + centre.x,
		halfWidthUnits + centre.x,
		-halfHeightUnits + centre.y,
		halfHeightUnits + centre.y,
		-1.0f, 1.0f
	);
}
