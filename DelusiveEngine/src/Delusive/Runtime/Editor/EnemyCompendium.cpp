#include <Delusive/Runtime/Editor/EnemyCompendium.h>
#include <Delusive/Runtime/Editor/SceneEditor.h>
#include <Delusive/Runtime/Agents/EnemyAgent.h>
#include <Delusive/Runtime/Components/DelusiveComponents.h>
#include <Delusive/Runtime/Collision/HurtboxCollider.h>
#include <Delusive/Runtime/Core/DelusiveClone.h>
#include <Delusive/Runtime/Core/GameManager.h>
#include <Delusive/Runtime/Scene/Scene.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Scripting/EnemyScript.h>
#include <Delusive/Internal/Rendering/DelusiveRenderer.h>
#include <imgui/imgui.h>
#include <glm/glm.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
	//Enemies share a team, so their attacks and explosions pass over each other
	constexpr int EnemyTeam = 2;
	constexpr float RowHeight = 44.0f;

	//$NAME is replaced with the script's name
	const char* ScriptHeaderTemplate =
R"(#pragma once
#include <Delusive/Scripting/EnemyScript.h>

class $NAME : public EnemyScript {
public:
	$NAME();
	void RegisterProperties() override;

	std::string GetType() const override { return "$NAME"; }

	void Update(float deltaTime) override;
	void SyncTick(TickState&) override;
	const char* StateName(int) const override;

private:
	enum State { Idle, Chase };

	//Tuning - registered, so it shows in the inspector and saves with the enemy
	float sightRange = 6.0f;
};
)";

	const char* ScriptSourceTemplate =
R"(#include <Scripts/EnemyLogic/$NAME.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <Delusive/Runtime/Core/TickState.h>

$NAME::$NAME() {
	RegisterProperties();
}

void $NAME::RegisterProperties() {
	//EnemyScript's constructor already registered the base fields
	registry->Register("sightRange", &sightRange);
}

void $NAME::Update(float deltaTime) {
	EnemyScript::Update(deltaTime);
	if (!HasTarget()) return;

	switch (GetState()) {
	case Idle:
		if (DistanceToTarget() < sightRange) SetState(Chase);
		break;
	case Chase:
		MoveTo(TargetPosition());
		break;
	}
}

void $NAME::SyncTick(TickState& state) {
	EnemyScript::SyncTick(state);
	//Every field Update changes needs a line here, or rewind won't restore it
}

const char* $NAME::StateName(int state) const {
	switch (state) {
	case Idle: return "Idle";
	case Chase: return "Chase";
	}
	return nullptr;
}
)";

	std::string FillTemplate(std::string text, const std::string& name) {
		const std::string key = "$NAME";
		for (size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + name.size())) {
			text.replace(at, key.size(), name);
		}
		return text;
	}

	bool WriteText(const std::string& path, const std::string& text) {
		std::ofstream out(path);
		if (!out.is_open()) {
			std::cerr << "[EnemyCompendium] Failed to write: " << path << std::endl;
			return false;
		}
		out << text;
		return true;
	}

	//Dim text that wraps to the panel
	void Hint(const char* text) {
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
		ImGui::TextWrapped("%s", text);
		ImGui::PopStyleColor();
	}

	ImTextureRef Tex(unsigned int id) {
		return ImTextureRef(static_cast<ImTextureID>(id));
	}

	EnemyScript* FindEnemyScript(Agent& agent) {
		for (ScriptComponent* component : agent.GetComponentsOfType<ScriptComponent>()) {
			if (auto* script = dynamic_cast<EnemyScript*>(component->GetScript())) return script;
		}
		return nullptr;
	}

	std::vector<std::filesystem::path> FilesIn(const char* folder, const char* extension) {
		std::vector<std::filesystem::path> files;
		std::error_code ec;
		for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
			if (entry.is_regular_file() && entry.path().extension() == extension) files.push_back(entry.path());
		}
		std::sort(files.begin(), files.end());
		return files;
	}
}

EnemyCompendium::EnemyCompendium(DelusiveInstance& instance)
	: instance(instance), editor(std::make_unique<SceneEditor>(instance, true, "Enemy")) {
}

EnemyCompendium::~EnemyCompendium() = default;

std::vector<std::string> EnemyCompendium::Refresh() {
	entries.clear();
	std::vector<std::string> names;
	for (const auto& file : FilesIn(AGENT_PATH, AGENT_EXT)) {
		std::unique_ptr<Agent> agent = Agent::LoadFromFile(file.string(), instance);
		auto* enemy = dynamic_cast<EnemyAgent*>(agent.get());
		if (!enemy) continue;

		Entry entry;
		entry.name = file.stem().string();
		entry.description = enemy->GetDescription();
		entry.health = enemy->GetMaxHealth();
		if (SpriteComponent* sprite = enemy->GetComponent<SpriteComponent>()) entry.sprite = sprite->GetTexturePath();
		if (ScriptComponent* script = enemy->GetComponent<ScriptComponent>()) {
			if (BehaviourScript* behaviour = script->GetScript()) entry.script = behaviour->GetType();
		}
		names.push_back(entry.name);
		entries.push_back(std::move(entry));
	}

	arenas.clear();
	for (const auto& file : FilesIn(SCENE_PATH, SCENE_EXT)) arenas.push_back(file.stem().string());
	arena = std::min(arena, static_cast<int>(arenas.size()));
	return names;
}

std::unique_ptr<Agent> EnemyCompendium::CreateEnemy(const std::string& name) {
	auto enemy = std::make_unique<EnemyAgent>(instance);
	enemy->SetName(name);
	enemy->SetTeam(EnemyTeam);
	enemy->AddComponent<SpriteComponent>()->SetTexturePath(DEFAULT_SPRITE);
	enemy->AddComponent<HurtboxCollider>()->SetName("Hurtbox");
	enemy->AddComponent<ScriptComponent>()->SetName("Behaviour");
	enemy->AddComponent<PathfindingComponent>()->SetName("Pathfinding");
	return enemy;
}

std::string EnemyCompendium::Render(Scene& scene, bool playing, const std::string& open) {
	std::string picked;
	ListPanel(open, playing, picked);
	editor->Render(scene, playing);
	if (playing && showLabels) DrawLabels(scene);
	ScriptPopup();
	return picked;
}

void EnemyCompendium::ListPanel(const std::string& open, bool playing, std::string& picked) {
	if (!ImGui::Begin(ListWindow)) {
		ImGui::End();
		return;
	}

	ImGui::SeparatorText("Compendium");
	if (entries.empty()) Hint("No enemies yet - click New at the top");
	for (const Entry& entry : entries) {
		ImGui::PushID(entry.name.c_str());
		const ImVec2 start = ImGui::GetCursorPos();
		if (ImGui::Selectable("##entry", entry.name == open, ImGuiSelectableFlags_AllowOverlap, ImVec2(0.0f, RowHeight))) picked = entry.name;
		if (!entry.description.empty()) ImGui::SetItemTooltip("%s", entry.description.c_str());
		ImGui::SetCursorPos(start);

		if (!entry.sprite.empty()) ImGui::Image(Tex(instance.renderer.GetTexture(entry.sprite)), ImVec2(RowHeight, RowHeight));
		else ImGui::Dummy(ImVec2(RowHeight, RowHeight));
		ImGui::SameLine();
		ImGui::BeginGroup();
		ImGui::TextUnformatted(entry.name.c_str());
		ImGui::TextDisabled("%d HP | %s", entry.health, entry.script.empty() ? "no script" : entry.script.c_str());
		ImGui::EndGroup();
		ImGui::PopID();
	}

	TestSection(playing);
	ScriptSection();
	ImGui::End();
}

void EnemyCompendium::TestSection(bool playing) {
	ImGui::SeparatorText("Test fight");
	ImGui::BeginDisabled(playing);
	const char* arenaName = arena == 0 ? "Empty arena" : arenas[arena - 1].c_str();
	if (ImGui::BeginCombo("Arena", arenaName)) {
		if (ImGui::Selectable("Empty arena", arena == 0)) arena = 0;
		for (int i = 0; i < static_cast<int>(arenas.size()); ++i) {
			if (ImGui::Selectable(arenas[i].c_str(), arena == i + 1)) arena = i + 1;
		}
		ImGui::EndCombo();
	}
	ImGui::SetItemTooltip("A scene to fight in, for walls and pathing. Without a player it gets the default one");
	ImGui::SliderInt("Enemies", &testCount, 1, 8);
	ImGui::DragFloat("Distance", &testDistance, 0.1f, 0.5f, 30.0f, "%.1f units");
	ImGui::SetItemTooltip("How far from the player the enemies start");
	ImGui::EndDisabled();
	ImGui::Checkbox("Show script states", &showLabels);
	Hint("Test at the top starts it, unsaved edits included. F5 pause, F4/F6 step, F7/F8 slow down");
}

void EnemyCompendium::ScriptSection() {
	ImGui::SeparatorText("Behaviour scripts");
	if (ImGui::Button("New script...")) openScriptPopup = true;
	ImGui::SetItemTooltip("Writes a starter EnemyScript into DelusiveScripts/.../EnemyLogic");
	if (!scriptResult.empty()) ImGui::TextWrapped("%s", scriptResult.c_str());
	else Hint("Rebuild after adding one - it then shows in the Script component's list");
}

void EnemyCompendium::ScriptPopup() {
	if (openScriptPopup) {
		ImGui::OpenPopup("NewEnemyScript");
		openScriptPopup = false;
	}
	if (!ImGui::BeginPopup("NewEnemyScript")) return;

	ImGui::TextUnformatted("Class name for the new script");
	if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
	const bool enter = ImGui::InputText("##scriptName", scriptName, sizeof(scriptName), ImGuiInputTextFlags_EnterReturnsTrue);
	const std::string name = scriptName;
	const std::string problem = ScriptNameProblem(name);
	if (!problem.empty()) ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", problem.c_str());

	ImGui::BeginDisabled(!problem.empty());
	const bool create = ImGui::Button("Create") || (enter && problem.empty());
	ImGui::EndDisabled();
	if (create) {
		scriptResult = WriteScript(name)
			? "Wrote " + name + ".h and " + name + ".cpp - rebuild, then pick " + name + " in the Script component"
			: "Could not write " + name + " - see the Log";
		scriptName[0] = '\0';
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
}

std::string EnemyCompendium::ScriptNameProblem(const std::string& name) const {
	if (name.empty()) return "Enter a name";
	if (!std::isupper(static_cast<unsigned char>(name.front()))) return "Start with a capital letter";
	for (char c : name) {
		if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return "Letters, digits and _ only";
	}
	if (!std::filesystem::exists(ENEMY_SCRIPT_HEADER_FOLDER)) return std::string("Folder ") + ENEMY_SCRIPT_HEADER_FOLDER + " not found";
	if (std::filesystem::exists(std::string(ENEMY_SCRIPT_HEADER_FOLDER) + name + ".h")) return name + " already exists";
	return "";
}

bool EnemyCompendium::WriteScript(const std::string& name) {
	const std::string header = std::string(ENEMY_SCRIPT_HEADER_FOLDER) + name + ".h";
	const std::string source = std::string(ENEMY_SCRIPT_SOURCE_FOLDER) + name + ".cpp";
	if (!WriteText(header, FillTemplate(ScriptHeaderTemplate, name))) return false;
	if (!WriteText(source, FillTemplate(ScriptSourceTemplate, name))) return false;
	std::cout << "[EnemyCompendium] Wrote script " << header << " and " << source << std::endl;
	return true;
}

void EnemyCompendium::StartTest(GameManager& game) {
	Scene& editing = game.GetEditorScene();
	if (editing.GetAgents().empty()) return;
	const Agent& enemy = *editing.GetAgents().front();

	game.Play();
	Scene& play = game.GetActiveScene();
	//Same ids as the enemy being edited, so the panels keep showing it
	std::unique_ptr<Agent> first = enemy.Clone(&play);

	if (arena > 0) play.LoadFromFile(std::string(SCENE_PATH) + arenas[arena - 1] + SCENE_EXT);
	else play.Clear();
	if (!play.FetchPlayerRaw()) editor->PopulateNewScene(play);

	Agent* player = play.FetchPlayerRaw();
	const glm::vec2 centre = player ? player->GetTransform().position : glm::vec2(0.0f);
	for (int i = 0; i < testCount; ++i) {
		std::unique_ptr<Agent> copy = i == 0 ? std::move(first)
			: DelusiveInstantiate<Agent>(enemy, instance, [&play](Agent& a) { a.LinkScene(&play); });
		if (!copy) continue;

		const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(testCount);
		copy->SetPosition(centre + glm::vec2(std::cos(angle), std::sin(angle)) * testDistance);
		for (ScriptComponent* script : copy->GetComponentsOfType<ScriptComponent>()) {
			if (player) script->SetTarget(player);
		}
		play.AddAgent(std::move(copy));
	}

	//The agent panels show the scene's first agent
	auto& agents = play.GetAgents();
	auto edited = std::find_if(agents.begin(), agents.end(), [&enemy](const std::unique_ptr<Agent>& a) { return a->GetID() == enemy.GetID(); });
	if (edited != agents.end()) std::rotate(agents.begin(), edited, edited + 1);
}

void EnemyCompendium::DrawLabels(Scene& scene) {
	const glm::mat4& projection = instance.renderer.GetProjection();
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	ImDrawList* draw = ImGui::GetBackgroundDrawList(ImGui::GetMainViewport());

	for (const auto& agent : scene.GetAgents()) {
		auto* enemy = dynamic_cast<EnemyAgent*>(agent.get());
		if (!enemy || enemy->IsDestroyed()) continue;

		const glm::vec4 clip = projection * glm::vec4(enemy->GetTransform().position, 0.0f, 1.0f);
		if (clip.w == 0.0f) continue;
		const ImVec2 screen((clip.x / clip.w * 0.5f + 0.5f) * display.x, (0.5f - clip.y / clip.w * 0.5f) * display.y);

		std::string label = std::to_string(enemy->GetHealth()) + "/" + std::to_string(enemy->GetMaxHealth()) + " HP";
		if (EnemyScript* script = FindEnemyScript(*enemy)) label = script->GetDebugLabel() + "  " + label;

		const ImVec2 size = ImGui::CalcTextSize(label.c_str());
		const ImVec2 at(screen.x - size.x * 0.5f, screen.y - RowHeight - size.y);
		draw->AddRectFilled(ImVec2(at.x - 3.0f, at.y - 1.0f), ImVec2(at.x + size.x + 3.0f, at.y + size.y + 1.0f), IM_COL32(0, 0, 0, 160), 3.0f);
		draw->AddText(at, IM_COL32(255, 220, 120, 255), label.c_str());
	}
}
