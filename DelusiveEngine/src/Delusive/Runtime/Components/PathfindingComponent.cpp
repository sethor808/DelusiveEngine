#include <Delusive/Runtime/Components/PathfindingComponent.h>
#include <Delusive/Runtime/Scene/PathfindingSystem.h>
#include <imgui/imgui.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <fstream>
#include <Delusive/Runtime/Core/TickState.h>

PathfindingComponent::PathfindingComponent(DelusiveInstance& instance)
    : Component(instance)
{
    RegisterProperties();
}

void PathfindingComponent::Update(float deltaTime) {

}

void PathfindingComponent::DrawImGui() {
    ImGui::Text("Pathfinding Component");
    ImGui::Separator();

    if (ImGui::ColorEdit4("Debug Color", glm::value_ptr(debugColor))) {
        // Color changed
    }

    ImGui::Text("Path Points: %zu", currentPath.size());
    if (!currentPath.empty()) {
        for (size_t i = 0; i < currentPath.size(); ++i) {
            ImGui::Text(" - (%.2f, %.2f)", currentPath[i].x, currentPath[i].y);
        }
    }

    if (ImGui::Button("Clear Path")) {
        currentPath.clear();
    }
}

void PathfindingComponent::RequestPath(glm::vec2 start, glm::vec2 end) {
    //currentPath = pathfindingSystem.FindPath(start, end);
}

void PathfindingComponent::SyncTick(TickState& state) {
	Component::SyncTick(state);
	state.Sync(currentPath);
	state.Sync(currentWaypoint);
}
