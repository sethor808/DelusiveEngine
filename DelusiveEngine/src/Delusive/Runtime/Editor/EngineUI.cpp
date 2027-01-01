#include <Delusive/Runtime/Editor/EngineUI.h>
#include <Delusive/Runtime/Agents/DelusiveAgents.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Internal/Rendering/DelusiveRenderer.h>
#include <Delusive/Runtime/Components/DelusiveComponents.h>
#include <Delusive/Runtime/Utils/DelusiveUtils.h>
#include <Delusive/Runtime/Utils/PropertyDraw.h>
#include <Delusive/Runtime/Scene/DelusiveSystems.h>
#include <Delusive/Runtime/Components/TransformComponent.h>
#include <Delusive/Runtime/UI/DelusiveUIRegistry.h>
#include <Delusive/Runtime/Editor/AnimatorEditor.h>
#include <Delusive/Runtime/Editor/AttackBuilder.h>
#include <Delusive/Runtime/Editor/SceneEditor.h>
#include <Delusive/Runtime/Editor/EnemyCompendium.h>
#include <Delusive/Runtime/Editor/EditorLog.h>
#include <Delusive/Runtime/Core/DelusiveLibrary.h>
#include <imgui/imgui_internal.h>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <sstream>

namespace {
	const ImVec4 PlayingBarColour(0.12f, 0.32f, 0.16f, 1.0f);
	const ImU32 PlayingFrameColour = IM_COL32(90, 220, 110, 255);
	const ImU32 TabStripColour = IM_COL32(14, 15, 20, 255);
	const ImVec4 TabColour(0.15f, 0.16f, 0.21f, 1.0f);
	const ImVec4 TabBorderColour(0.34f, 0.37f, 0.46f, 1.0f);
	const ImVec4 TabHoveredColour(0.22f, 0.24f, 0.30f, 1.0f);
	const ImVec4 ActiveTabColour(0.27f, 0.30f, 0.40f, 1.0f);
	const ImVec4 TabTextColour(0.62f, 0.64f, 0.70f, 1.0f);
	const ImU32 ActiveTabLineColour = IM_COL32(255, 190, 70, 255);

	struct ModeTab {
		EditorMode mode;
		const char* label;
		const char* tip;
	};
	const ModeTab ModeTabs[] = {
		{ EditorMode::SceneEditor, "Scene", "Lay out a level: place agents and systems, then Play" },
		{ EditorMode::AgentEditor, "Agent", "Build one reusable agent (a character or prop), saved as an .agent file" },
		{ EditorMode::EnemyCompendium, "Enemies", "Every enemy type: stats, behaviour script and a test fight against the player" },
		{ EditorMode::AnimatorEditor, "Animator", "Frames, hit/hurt boxes and transitions for a character's animation set" },
		{ EditorMode::AttackBuilder, "Attacks", "Combo maps: which pose each press leads to, its damage and timing, and a test fight" },
		{ EditorMode::UIBuilder, "UI", "Menus and HUD canvases" },
		{ EditorMode::GameView, "Game", "The scene as the player sees it, through its camera - press Play to try it" },
	};

	//An entry without keys starts a new group
	struct Shortcut {
		const char* keys;
		const char* action;
	};
	const Shortcut ShortcutSheet[] = {
		{ "", "Everywhere" },
		{ "Ctrl+S", "Save" },
		{ "Ctrl+Z", "Undo (everywhere but the UI Builder)" },
		{ "Ctrl+Y / Ctrl+Shift+Z", "Redo" },
		{ "Right-click an asset", "Rename, duplicate or delete it" },
		{ "", "Play" },
		{ "F3", "Game camera / free camera" },
		{ "F5", "Pause / resume the world" },
		{ "F4 / F6", "Step one tick back / forward (pauses first, hold to repeat)" },
		{ "F7 / F8", "Slower / faster (1, 1/2, 1/4, 1/8)" },
		{ "", "Scene" },
		{ "Click / drag", "Select / move an agent" },
		{ "Arrows", "Nudge the selected agent a pixel (Shift: a unit)" },
		{ "Delete", "Remove the selected agent, component or system" },
		{ "Ctrl+D", "Duplicate the selected agent" },
		{ "F / double-click", "Focus the selected agent" },
		{ "Middle or right drag", "Pan" },
		{ "Wheel", "Zoom" },
		{ "Home", "Reset the view" },
		{ "", "Animator" },
		{ "Space", "Play / pause" },
		{ "Left / Right", "Previous / next frame" },
		{ "Delete", "Remove the selected box (over the canvas) or frame (over the timeline)" },
		{ "Drag a frame tile", "Reorder frames" },
		{ "Middle or right drag", "Pan" },
		{ "Wheel", "Zoom at the cursor" },
		{ "Home", "Fit the frame" },
		{ "", "Attacks" },
		{ "+ on a card", "Add a follow-up, or drag it onto another card" },
		{ "Right-click a card", "Make a variant or delete it" },
		{ "Delete", "Remove the selected attack (over the map)" },
		{ "Middle drag", "Pan the map" },
		{ "", "UI Builder" },
		{ "Delete", "Remove the selected element (over the hierarchy)" },
		{ "Right-click", "Add inside or delete an element" },
	};

	const float DevSpeeds[] = { 1.0f, 0.5f, 0.25f, 0.125f };
	const char* const DevSpeedNames[] = { "1x", "1/2x", "1/4x", "1/8x" };
	constexpr int DevSpeedCount = static_cast<int>(std::size(DevSpeeds));
}

EngineUI::EngineUI(GameManager& game)
    : gameManager(game), instance(game.GetInstance())
{
    //Property pickers reach the factories through this
    DelusiveEditorContext::SetInstance(&instance);

    animatorEditor = std::make_unique<AnimatorEditor>(instance);
    sceneEditor = std::make_unique<SceneEditor>(instance);
	agentEditor = std::make_unique<SceneEditor>(instance, true);
	enemyCompendium = std::make_unique<EnemyCompendium>(instance);
	attackBuilder = std::make_unique<AttackBuilder>(instance);

    currentMode = EditorMode::SceneEditor;
    loadedAssets = LoadSceneList();
}

EngineUI::~EngineUI() = default;

void EngineUI::LinkEditorCamera(CameraAgent* cam) {
    editorCamera = cam;
    sceneEditor->LinkEditorCamera(cam);
	agentEditor->LinkEditorCamera(cam);
	enemyCompendium->GetEditor().LinkEditorCamera(cam);
}

bool EngineUI::ShowsScene() const {
	return currentMode == EditorMode::SceneEditor || currentMode == EditorMode::GameView;
}

bool EngineUI::EditsAgent() const {
	return currentMode == EditorMode::AgentEditor || currentMode == EditorMode::EnemyCompendium;
}

SceneEditor* EngineUI::ActiveSceneEditor() const {
	switch (currentMode) {
	case EditorMode::SceneEditor: return sceneEditor.get();
	case EditorMode::AgentEditor: return agentEditor.get();
	case EditorMode::EnemyCompendium: return &enemyCompendium->GetEditor();
	default: return nullptr;
	}
}

const char* ViewModeToString(EditorMode mode) {
    switch (mode) {
    case EditorMode::SceneEditor: return "Scene Editor";
	case EditorMode::AgentEditor: return "Agent Editor Panels"; //Renamed with the rebuild so the new panels get docked
	case EditorMode::EnemyCompendium: return "Enemy Compendium";
    case EditorMode::AnimatorEditor: return "Animator";
	case EditorMode::AttackBuilder: return "Attack Builder";
    case EditorMode::UIBuilder: return "UI Builder";
    case EditorMode::GameView: return "Game View";
    }
    return "Unknown";
}

std::vector<std::string> EngineUI::LoadSceneList() {
    std::vector<std::string> sceneNames;

    //Canvases are already loaded and may not be saved yet, so list them from the registry
    if (currentMode == EditorMode::UIBuilder) {
        for (UICanvas* canvas : gameManager.GetUIRegistry().List()) sceneNames.push_back(canvas->GetName());
        return sceneNames;
    }
    if (currentMode == EditorMode::EnemyCompendium) return enemyCompendium->Refresh();

    //Modes without an asset folder (UI Builder, Game View) just list nothing
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(AssetFolder(), ec)) {
        if (entry.is_regular_file()) {
            std::string filename = entry.path().stem().string();
            //filter by extension code
            const std::filesystem::path extension = entry.path().extension();
            if (extension == SCENE_EXT || extension == AGENT_EXT || extension == ANIM_EXT || extension == ATTACK_EXT) {
                sceneNames.push_back(filename);
            }
        }
    }

	if (currentMode == EditorMode::AttackBuilder) attackBuilder->SetFiles(sceneNames);
    return sceneNames;
}

void EngineUI::Render(Scene& topBarScene) {
    RenderTopBar(topBarScene);
    //The top bar may have stopped play - from here on edit whichever scene is live now
    Scene& scene = gameManager.GetActiveScene();
    DelusiveEditorContext::SetScene(&scene);

    TimeControls(scene);
    RenderStatusBar(scene);
    DockSpace();
    Shortcuts(scene);

    EmptyStateHint();
    ApplyUIPreviewScreen();

    switch (currentMode) {
    case EditorMode::SceneEditor:
        RenderSceneEditor(scene);
        break;
    case EditorMode::AgentEditor:
        RenderAgentEditor(scene);
        break;
    case EditorMode::EnemyCompendium:
        RenderEnemyCompendium(scene);
        break;
    case EditorMode::AnimatorEditor:
        RenderAnimatorEditor(scene);
        break;
	case EditorMode::AttackBuilder:
		RenderAttackBuilder(scene);
		break;
    case EditorMode::UIBuilder:
        RenderUIBuilder(scene);
        break;
	case EditorMode::GameView:
		//Nothing of the editor covers the game here
		break;
    }

	if (log && showLog) log->DrawImGui(&showLog);
}

void EngineUI::DockSpace() {
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImGuiID dockID = ImGui::GetID(ViewModeToString(currentMode));
    //Only when the layout has never been arranged - after that imgui.ini keeps it
    if (!ImGui::DockBuilderGetNode(dockID)) BuildDefaultLayout(dockID);
    ImGui::DockSpaceOverViewport(dockID, viewport, ImGuiDockNodeFlags_PassthruCentralNode);
}

void EngineUI::BuildDefaultLayout(ImGuiID dockID) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::DockBuilderAddNode(dockID, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodePos(dockID, viewport->WorkPos);
    ImGui::DockBuilderSetNodeSize(dockID, viewport->WorkSize);

    //Each split takes its fraction of what is left in the middle
    ImGuiID centre = dockID;
    auto Split = [&centre](ImGuiDir dir, float fraction) {
        return ImGui::DockBuilderSplitNode(centre, dir, fraction, nullptr, &centre);
    };

    switch (currentMode) {
	case EditorMode::SceneEditor:
	case EditorMode::AgentEditor: {
		const SceneEditor* editor = ActiveSceneEditor();
		const ImGuiID left = Split(ImGuiDir_Left, 0.18f);
		const ImGuiID right = Split(ImGuiDir_Right, 0.34f);
		ImGui::DockBuilderDockWindow(editor->HierarchyWindow(), left);
		ImGui::DockBuilderDockWindow(editor->InspectorWindow(), right);
		break;
	}
	case EditorMode::EnemyCompendium: {
		const SceneEditor* editor = ActiveSceneEditor();
		const ImGuiID left = Split(ImGuiDir_Left, 0.24f);
		const ImGuiID right = Split(ImGuiDir_Right, 0.34f);
		ImGuiID components = 0;
		const ImGuiID list = ImGui::DockBuilderSplitNode(left, ImGuiDir_Up, 0.6f, nullptr, &components);
		ImGui::DockBuilderDockWindow(EnemyCompendium::ListWindow, list);
		ImGui::DockBuilderDockWindow(editor->HierarchyWindow(), components);
		ImGui::DockBuilderDockWindow(editor->InspectorWindow(), right);
		break;
	}
    case EditorMode::AnimatorEditor: {
        const ImGuiID bottom = Split(ImGuiDir_Down, 0.28f);
        const ImGuiID left = Split(ImGuiDir_Left, 0.22f);
        const ImGuiID right = Split(ImGuiDir_Right, 0.28f);
        ImGui::DockBuilderDockWindow(AnimatorEditor::SetWindow, left);
        ImGui::DockBuilderDockWindow(AnimatorEditor::FrameWindow, right);
        ImGui::DockBuilderDockWindow(AnimatorEditor::TimelineWindow, bottom);
        ImGui::DockBuilderDockWindow(AnimatorEditor::CanvasWindow, centre);
        break;
    }
	case EditorMode::AttackBuilder: {
		const ImGuiID left = Split(ImGuiDir_Left, 0.2f);
		const ImGuiID right = Split(ImGuiDir_Right, 0.3f);
		const ImGuiID bottom = Split(ImGuiDir_Down, 0.58f);
		ImGui::DockBuilderDockWindow(AttackBuilder::ListWindow, left);
		ImGui::DockBuilderDockWindow(AttackBuilder::InspectorWindow, right);
		ImGui::DockBuilderDockWindow(AttackBuilder::MapWindow, bottom);
		ImGui::DockBuilderDockWindow(AttackBuilder::PreviewWindow, centre);
		break;
	}
    case EditorMode::UIBuilder:
        ImGui::DockBuilderDockWindow(UIBuilderPanelWindow, Split(ImGuiDir_Right, 0.3f));
        break;
    default:
        break;
    }
    ImGui::DockBuilderFinish(dockID);
}

bool EngineUI::CanUndo() const {
	if (const SceneEditor* editor = ActiveSceneEditor()) return !gameManager.IsPlaying() && editor->CanUndo();
	if (currentMode == EditorMode::AttackBuilder) return !gameManager.IsPlaying() && attackBuilder->CanUndo();
	return currentMode == EditorMode::AnimatorEditor && animatorEditor->CanUndo();
}

bool EngineUI::CanRedo() const {
	if (const SceneEditor* editor = ActiveSceneEditor()) return !gameManager.IsPlaying() && editor->CanRedo();
	if (currentMode == EditorMode::AttackBuilder) return !gameManager.IsPlaying() && attackBuilder->CanRedo();
	return currentMode == EditorMode::AnimatorEditor && animatorEditor->CanRedo();
}

void EngineUI::Undo(Scene& scene) {
	if (!CanUndo()) return;
	if (SceneEditor* editor = ActiveSceneEditor()) editor->Undo(scene);
	else if (currentMode == EditorMode::AttackBuilder) attackBuilder->Undo();
	else animatorEditor->Undo();
}

void EngineUI::Redo(Scene& scene) {
	if (!CanRedo()) return;
	if (SceneEditor* editor = ActiveSceneEditor()) editor->Redo(scene);
	else if (currentMode == EditorMode::AttackBuilder) attackBuilder->Redo();
	else animatorEditor->Redo();
}

void EngineUI::Shortcuts(Scene& scene) {
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) SaveCurrent(scene);
    //Text fields keep their own Ctrl+Z
    if (ImGui::GetIO().WantTextInput) return;
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y) || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) Redo(scene);
    else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) Undo(scene);
}

//Applied to the live clock every frame, since Play starts from a fresh clock
void EngineUI::TimeControls(Scene& scene) {
	if (!gameManager.IsPlaying()) {
		devPaused = false;
		return;
	}

	//The last ten seconds are kept so F4 can step back through them
	scene.RecordTicks(true);

	if (!ImGui::GetIO().WantTextInput) {
		if (ImGui::IsKeyPressed(ImGuiKey_F3, false) && !ShowsGameView()) ToggleFreeCamera(scene);
		if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) devPaused = !devPaused;
		if (ImGui::IsKeyPressed(ImGuiKey_F4)) {
			if (devPaused) scene.StepBackTick();
			devPaused = true;
		}
		//Replays kept ticks after a step back, then runs new ones
		if (ImGui::IsKeyPressed(ImGuiKey_F6)) {
			if (devPaused && !scene.StepForwardTick()) scene.GetClock().Step();
			devPaused = true;
		}
		if (ImGui::IsKeyPressed(ImGuiKey_F7, false)) devSpeed = std::min(devSpeed + 1, DevSpeedCount - 1);
		if (ImGui::IsKeyPressed(ImGuiKey_F8, false)) devSpeed = std::max(devSpeed - 1, 0);
	}

	WorldClock& clock = scene.GetClock();
	clock.SetHold("DevPause", devPaused);
	clock.SetTimeScale("DevSpeed", DevSpeeds[devSpeed]);
}

void EngineUI::ToggleFreeCamera(Scene& scene) {
	freeCamera = !freeCamera;
	//The free view starts where the game camera is, so the switch doesn't jump
	CameraAgent* sceneCam = scene.GetMainCamera();
	if (!freeCamera || !sceneCam || !editorCamera) return;
	editorCamera->SetPan(sceneCam->GetCentre());
	editorCamera->SetZoom(sceneCam->GetZoom());
}

void EngineUI::SwitchMode(Scene& scene, EditorMode mode) {
    currentMode = mode;
    selectedAsset = "None";

    animatorEditor->Close();
	attackBuilder->Close();

    scene.Clear();

    switch (mode) {
    case EditorMode::SceneEditor:
        scene.SetName("Scene Editor");
        break;
    case EditorMode::AgentEditor:
        scene.SetName("Agent Editor");
        break;
    case EditorMode::EnemyCompendium:
        scene.SetName("Enemies");
        break;
    case EditorMode::AnimatorEditor:
        scene.SetName("Animator");
        break;
	case EditorMode::AttackBuilder:
		scene.SetName("Attacks");
		break;
    case EditorMode::UIBuilder:
        scene.SetName("UI Builder");
        selectedUIElement = nullptr;
        editingCanvas = nullptr;
        BuildUIPreview(scene);
        break;
    default:
        scene.SetName("New Scene");
    }
    sceneEditor->SceneLoaded(scene);
	//Undo must not bring back what was open the last time this mode was used
	if (EditsAgent()) ActiveSceneEditor()->SceneLoaded(scene);

    loadedAssets = LoadSceneList();
}

void EngineUI::OpenAsset(Scene& scene, const std::string& asset) {
    selectedAsset = asset;
    std::string fullPath = GetPath(asset);
    switch (currentMode) {
	case EditorMode::SceneEditor:
	case EditorMode::GameView: {
        scene.LoadFromFile(fullPath);
        sceneEditor->SceneLoaded(scene);
        break;
    }
    case EditorMode::AgentEditor:
    case EditorMode::EnemyCompendium: {
        LoadAgentAsset(scene, fullPath);
        break;
    }
    case EditorMode::AnimatorEditor: {
        animatorEditor->Open(fullPath);
        break;
    }
	case EditorMode::AttackBuilder: {
		if (!attackBuilder->Open(fullPath)) SetStatus("Could not open " + asset + " - see the Log", true);
		break;
	}
    case EditorMode::UIBuilder: {
        OpenCanvas(scene, gameManager.GetUIRegistry().Get(asset));
        break;
    }
    default: break;
    }
}

void EngineUI::StartIn(Scene& scene, EditorMode mode, const std::string& asset) {
    SwitchMode(scene, mode);
    if (!asset.empty()) OpenAsset(scene, asset);
}

void EngineUI::LoadAgentAsset(Scene& scene, const std::string& path) {
    scene.ClearAgents();
    if (auto agent = Agent::LoadFromFile(path, instance, &scene)) {
        scene.AddAgent(std::move(agent));
    }
	else {
		selectedAsset = "None";
		SetStatus("Could not open " + path + " - see the Log", true);
	}
	ActiveSceneEditor()->SceneLoaded(scene);
}

std::string EngineUI::GetPath(std::string fileName) {
    std::string fullPath = "";
    switch (currentMode) {
	case EditorMode::SceneEditor:
	case EditorMode::GameView:
        return std::string(SCENE_PATH) + fileName + SCENE_EXT;
    case EditorMode::AgentEditor:
    case EditorMode::EnemyCompendium:
        return std::string(AGENT_PATH) + fileName + AGENT_EXT;
    case EditorMode::AnimatorEditor:
        return std::string(ANIM_PATH) + fileName + ANIM_EXT;
	case EditorMode::AttackBuilder:
		return std::string(ATTACK_PATH) + fileName + ATTACK_EXT;
    default:
        return "";
    }
}

void EngineUI::MoveEditorCameraTo(Agent* agent) {
    if (!agent || !editorCamera) return;

    editorCamera->SetPan(agent->GetTransform().position);
}

bool EngineUI::HasOpenAsset() const {
	switch (currentMode) {
	case EditorMode::AnimatorEditor: return animatorEditor->HasSet();
	case EditorMode::AttackBuilder: return attackBuilder->HasSet();
	case EditorMode::UIBuilder: return editingCanvas != nullptr;
	default: return !selectedAsset.empty() && selectedAsset != "None";
	}
}

bool EngineUI::HasUnsavedChanges() {
	if (!HasOpenAsset()) return false;
	switch (currentMode) {
	case EditorMode::SceneEditor:
	case EditorMode::GameView: return sceneEditor->IsDirty();
	case EditorMode::AgentEditor:
	case EditorMode::EnemyCompendium: return ActiveSceneEditor()->IsDirty();
	case EditorMode::AnimatorEditor: return animatorEditor->IsDirty();
	case EditorMode::AttackBuilder: return attackBuilder->IsDirty();
	default: return false;
	}
}

bool EngineUI::SaveCurrent(Scene& scene) {
	if (!HasOpenAsset() || gameManager.IsPlaying()) return false;

	bool saved = false;
	const std::string savePath = GetPath(selectedAsset);
	switch (currentMode) {
	case EditorMode::SceneEditor:
	case EditorMode::GameView: {
		bool reloaded = false;
		saved = scene.SaveToFile(savePath, &reloaded);
		if (saved) {
			//A copy saved under a new name carries fresh ids - its history starts here
			if (reloaded) sceneEditor->SceneLoaded(scene);
			else sceneEditor->SceneSaved(scene);
		}
		break;
	}
	case EditorMode::AgentEditor:
	case EditorMode::EnemyCompendium: {
		if (scene.GetAgents().empty()) break;
		bool remapped = false;
		saved = scene.GetAgents().front()->SaveToFile(savePath, &remapped);
		//Saved as a copy - reload so the live agent carries the copy's fresh ids
		if (saved && remapped) LoadAgentAsset(scene, savePath);
		else if (saved) ActiveSceneEditor()->SceneSaved(scene);
		break;
	}
	case EditorMode::AnimatorEditor:
		saved = animatorEditor->Save(savePath);
		break;
	case EditorMode::AttackBuilder:
		saved = attackBuilder->Save(savePath);
		break;
	case EditorMode::UIBuilder:
		//Every canvas goes back to its own .canvas file; new ones get CANVAS_PATH/<name>
		saved = gameManager.GetUIRegistry().SaveAll();
		break;
	default:
		break;
	}
	loadedAssets = LoadSceneList();
	if (!saved) SetStatus("Save failed - see the Log", true);
	else if (currentMode == EditorMode::UIBuilder) SetStatus("Saved all canvases");
	else SetStatus("Saved " + selectedAsset);
	return saved;
}

void EngineUI::BeginAssetName(const std::string& asset, bool duplicate) {
	assetNameSource = asset;
	duplicatingAsset = duplicate;
	std::snprintf(renameBuffer, sizeof(renameBuffer), "%s%s", asset.c_str(), duplicate ? " copy" : "");
	openRenamePopup = true;
}

std::string EngineUI::AssetNameProblem(const std::string& name) {
	if (name.empty()) return "Enter a name";
	if (name.find_first_of("/\\:*?\"<>|") != std::string::npos) return "Names can't contain / \\ : * ? \" < > |";
	if (std::filesystem::exists(GetPath(name))) return name + " already exists";
	return "";
}

void EngineUI::AssetNamePopup() {
	if (openRenamePopup) {
		ImGui::OpenPopup("AssetNamePopup");
		openRenamePopup = false;
	}
	if (!ImGui::BeginPopup("AssetNamePopup")) return;

	ImGui::Text(duplicatingAsset ? "Duplicate %s as" : "Rename %s to", assetNameSource.c_str());
	if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
	const bool enter = ImGui::InputText("##assetName", renameBuffer, sizeof(renameBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
	const std::string name = renameBuffer;
	const std::string problem = AssetNameProblem(name);
	if (!problem.empty()) ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", problem.c_str());

	ImGui::BeginDisabled(!problem.empty());
	const bool confirm = ImGui::Button(duplicatingAsset ? "Duplicate" : "Rename") || (enter && problem.empty());
	ImGui::EndDisabled();
	if (confirm) {
		if (duplicatingAsset) DuplicateAsset(assetNameSource, name);
		else RenameAsset(assetNameSource, name);
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
}

void EngineUI::RenameAsset(const std::string& from, const std::string& to) {
	const std::string fromPath = GetPath(from);
	const std::string toPath = GetPath(to);
	std::error_code ec;
	std::filesystem::rename(fromPath, toPath, ec);
	if (ec) {
		std::cerr << "[EngineUI] Rename failed: " << fromPath << " -> " << toPath << ": " << ec.message() << std::endl;
		SetStatus("Rename failed - see the Log", true);
		return;
	}

	//Same blocks and ids, indexed under the new file - links to them still resolve
	DelusiveLibrary& library = instance.delusiveLibrary;
	library.RemoveFile(fromPath);
	library.LoadFile(toPath);

	if (selectedAsset == from) selectedAsset = to;
	loadedAssets = LoadSceneList();
	SetStatus("Renamed " + from + " to " + to);
}

void EngineUI::DuplicateAsset(const std::string& from, const std::string& to) {
	const std::string fromPath = GetPath(from);
	DelusiveLibrary& library = instance.delusiveLibrary;
	if (library.ListFile(fromPath).empty()) library.LoadFile(fromPath);

	std::vector<DelusiveParser::DataBlock> blocks;
	for (const DelusiveParser::DataBlock* block : library.ListFile(fromPath)) blocks.push_back(*block);
	if (blocks.empty()) {
		SetStatus("Duplicate failed - nothing saved in " + from, true);
		return;
	}

	//The file's own object (scene, agent, set) takes the new name
	auto name = blocks.front().properties.find("name");
	if (name != blocks.front().properties.end()) {
		std::ostringstream quoted;
		quoted << std::quoted(to);
		name->second = quoted.str();
	}

	//Writing ids another file owns gives them fresh ones, so the copy stands on its own
	if (!library.WriteFile(GetPath(to), std::move(blocks))) {
		SetStatus("Duplicate failed - see the Log", true);
		return;
	}
	loadedAssets = LoadSceneList();
	SetStatus("Duplicated " + from + " as " + to);
}

void EngineUI::Guarded(std::function<void(Scene&)> action) {
	StopPlaying(gameManager.GetActiveScene());
	CommitEdits();
	if (HasUnsavedChanges()) {
		pendingAction = std::move(action);
		unsavedPrompt = true;
		return;
	}
	action(gameManager.GetActiveScene());
}

void EngineUI::CommitEdits() {
	SceneEditor* editor = ActiveSceneEditor();
	if (editor && !gameManager.IsPlaying()) editor->CommitEdits(gameManager.GetActiveScene());
}

bool EngineUI::RequestClose() {
	CommitEdits();
	if (closeApproved || !HasUnsavedChanges()) return true;
	pendingAction = [this](Scene&) { closeApproved = true; };
	unsavedPrompt = true;
	return false;
}

void EngineUI::UnsavedPrompt() {
	if (unsavedPrompt) {
		ImGui::OpenPopup("Unsaved changes");
		unsavedPrompt = false;
	}
	if (!ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

	ImGui::Text("%s has unsaved changes.", selectedAsset.c_str());
	Scene& editing = gameManager.GetActiveScene();
	bool proceed = false;
	if (ImGui::Button("Save")) {
		StopPlaying(editing);
		proceed = SaveCurrent(gameManager.GetActiveScene());
	}
	ImGui::SameLine();
	if (ImGui::Button("Don't save")) proceed = true;
	ImGui::SameLine();
	if (ImGui::Button("Cancel")) {
		pendingAction = nullptr;
		ImGui::CloseCurrentPopup();
	}

	if (proceed) {
		auto action = std::move(pendingAction);
		pendingAction = nullptr;
		ImGui::CloseCurrentPopup();
		if (action) action(gameManager.GetActiveScene());
	}
	ImGui::EndPopup();
}

void EngineUI::SetStatus(const std::string& message, bool error) {
	statusMessage = message;
	statusError = error;
	statusTime = ImGui::GetTime();
}

void EngineUI::RenderStatusBar(Scene& scene) {
	const bool playing = gameManager.IsPlaying();
	//Play is tinted everywhere it shows - both bars and a frame round the window
	if (playing) {
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const ImVec2 max(viewport->WorkPos.x + viewport->WorkSize.x, viewport->WorkPos.y + viewport->WorkSize.y);
		ImGui::GetForegroundDrawList(ImGui::GetMainViewport())->AddRect(viewport->WorkPos, max, PlayingFrameColour, 0.0f, 0, 3.0f);
		ImGui::PushStyleColor(ImGuiCol_MenuBarBg, PlayingBarColour);
	}

	const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar;
	if (ImGui::BeginViewportSideBar("##StatusBar", ImGui::GetMainViewport(), ImGuiDir_Down, ImGui::GetFrameHeight(), flags)) {
		if (ImGui::BeginMenuBar()) {
			if (playing) ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "PLAYING - changes made now are dropped on Stop");
			else ImGui::TextDisabled("Editing");
			ImGui::Separator();

			if (playing && (devPaused || devSpeed > 0)) {
				const ImVec4 devColour(1.0f, 0.85f, 0.3f, 1.0f);
				if (devPaused) ImGui::TextColored(devColour, "PAUSED - F4/F6 step, F5 resumes");
				if (const int back = scene.GetTicksBack(); back > 0) ImGui::TextColored(devColour, "%d ticks back", back);
				if (devSpeed > 0) ImGui::TextColored(devColour, "Speed %s", DevSpeedNames[devSpeed]);
				ImGui::Separator();
			}

			if (HasOpenAsset()) {
				if (HasUnsavedChanges()) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Unsaved changes");
				else ImGui::TextDisabled("Saved");
				ImGui::Separator();
			}

			//Results of the last action stay up for a few seconds
			if (!statusMessage.empty() && ImGui::GetTime() - statusTime < 4.0) {
				const ImVec4 colour = statusError ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.6f, 0.9f, 0.6f, 1.0f);
				ImGui::TextColored(colour, "%s", statusMessage.c_str());
				ImGui::Separator();
			}

			if (SceneEditor* editor = ActiveSceneEditor()) editor->DrawStatusItems(scene);
			else if (currentMode == EditorMode::GameView) {
				if (CameraAgent* cam = scene.GetMainCamera()) ImGui::Text("Viewing through %s", cam->GetName().c_str());
				else ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "No camera in this scene - showing the editor view. Add a CameraAgent in Scene mode");
			}

			//Frame timer, right aligned
			char timing[160];
			std::snprintf(timing, sizeof(timing), "%.0f fps | %.2f ms work (update %.2f, draw %.2f) | %d batches",
				frameStats.frameMs > 0.0f ? 1000.0f / frameStats.frameMs : 0.0f,
				frameStats.workMs, frameStats.updateMs, frameStats.drawMs, frameStats.batches);
			const float timingWidth = ImGui::CalcTextSize(timing).x + ImGui::GetStyle().ItemSpacing.x * 2.0f;
			ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - timingWidth));
			ImGui::TextDisabled("%s", timing);
			ImGui::EndMenuBar();
		}
	}
	ImGui::End();
	if (playing) ImGui::PopStyleColor();
}

void EngineUI::SetFrameStats(const FrameStats& latest) {
	const float blend = 0.05f;
	frameStats.frameMs += (latest.frameMs - frameStats.frameMs) * blend;
	frameStats.workMs += (latest.workMs - frameStats.workMs) * blend;
	frameStats.updateMs += (latest.updateMs - frameStats.updateMs) * blend;
	frameStats.drawMs += (latest.drawMs - frameStats.drawMs) * blend;
	frameStats.batches = latest.batches;
}

void EngineUI::ShortcutsPopup() {
	if (!ImGui::BeginPopup("Shortcuts")) return;
	if (ImGui::BeginTable("ShortcutTable", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
		for (const Shortcut& shortcut : ShortcutSheet) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			if (shortcut.keys[0] == '\0') {
				ImGui::SeparatorText(shortcut.action);
				ImGui::TableNextColumn();
				continue;
			}
			ImGui::TextUnformatted(shortcut.keys);
			ImGui::TableNextColumn();
			ImGui::TextDisabled("%s", shortcut.action);
		}
		ImGui::EndTable();
	}
	ImGui::EndPopup();
}

const char* EngineUI::AssetFolder() const {
	switch (currentMode) {
	case EditorMode::SceneEditor:
	case EditorMode::GameView: return SCENE_PATH;
	case EditorMode::AgentEditor:
	case EditorMode::EnemyCompendium: return AGENT_PATH;
	case EditorMode::AnimatorEditor: return ANIM_PATH;
	case EditorMode::AttackBuilder: return ATTACK_PATH;
	default: return "";
	}
}

std::string EngineUI::EmptyAssetsHint() const {
	if (currentMode == EditorMode::UIBuilder) return "No canvases yet - click New";
	if (currentMode == EditorMode::EnemyCompendium) return "No enemies yet - click New";
	const std::string folder = AssetFolder();
	if (folder.empty()) return "Nothing to open here";
	if (!std::filesystem::exists(folder)) {
		return "Folder " + folder + " not found - assets are looked for next to the launch folder ("
			+ std::filesystem::current_path().string() + ")";
	}
	return "Nothing in " + folder + " yet - click New";
}

void EngineUI::EmptyStateHint() {
	if (HasOpenAsset() || gameManager.IsPlaying()) return;
	if (!ShowsScene() && !EditsAgent()) return;

	const char* title = ShowsScene() ? "No scene open" : currentMode == EditorMode::EnemyCompendium ? "No enemy open" : "No agent open";
	const char* hint = "Pick one from the list at the top, or click New";
	if (currentMode == EditorMode::GameView) hint = "Pick a scene from the list at the top";
	const std::string missing = loadedAssets.empty() ? EmptyAssetsHint() : "";

	//Drawn behind the panels, in the middle of the view
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const ImVec2 centre(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + viewport->WorkSize.y * 0.4f);
	ImDrawList* draw = ImGui::GetBackgroundDrawList(ImGui::GetMainViewport());
	float y = centre.y;
	auto Line = [&](const std::string& text, float scale, ImU32 colour) {
		const float size = ImGui::GetFontSize() * scale;
		const ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
		draw->AddText(ImGui::GetFont(), size, ImVec2(centre.x - extent.x * 0.5f, y), colour, text.c_str());
		y += extent.y + 6.0f;
	};
	Line(title, 1.4f, IM_COL32(230, 230, 230, 255));
	Line(hint, 1.0f, IM_COL32(170, 170, 170, 255));
	if (!missing.empty()) Line(missing, 1.0f, IM_COL32(255, 170, 90, 255));
}

void EngineUI::RenderTopBar(Scene& scene) {
    const bool playTint = gameManager.IsPlaying();
    if (playTint) ImGui::PushStyleColor(ImGuiCol_MenuBarBg, PlayingBarColour);
    if (ImGui::BeginMainMenuBar()) {
		//Modes as a tab strip, set apart from the action buttons - the open tab is lit and underlined
		ImDrawList* draw = ImGui::GetWindowDrawList();
		draw->ChannelsSplit(2);
		draw->ChannelsSetCurrent(1);
		const ImVec2 stripMin(ImGui::GetCursorScreenPos().x - 4.0f, ImGui::GetWindowPos().y);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, ImGui::GetStyle().ItemSpacing.y));
		ImGui::PushStyleColor(ImGuiCol_Border, TabBorderColour);
		for (const ModeTab& tab : ModeTabs) {
			const bool open = currentMode == tab.mode;
			ImGui::PushStyleColor(ImGuiCol_Button, open ? ActiveTabColour : TabColour);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, open ? ActiveTabColour : TabHoveredColour);
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, ActiveTabColour);
			ImGui::PushStyleColor(ImGuiCol_Text, open ? ImGui::GetStyle().Colors[ImGuiCol_Text] : TabTextColour);
			const bool clicked = ImGui::Button(tab.label);
			ImGui::PopStyleColor(4);
			if (open) {
				const ImVec2 min = ImGui::GetItemRectMin();
				const ImVec2 max = ImGui::GetItemRectMax();
				draw->AddLine(ImVec2(min.x, max.y - 1.0f), ImVec2(max.x, max.y - 1.0f), ActiveTabLineColour, 2.0f);
			}
			if (clicked && !open) {
				const EditorMode mode = tab.mode;
				//Scene and Game View share the open scene, and play carries on between them
				if (ShowsScene() && (mode == EditorMode::SceneEditor || mode == EditorMode::GameView)) {
					sceneEditor->ClearSelection(gameManager.GetActiveScene());
					currentMode = mode;
				}
				else Guarded([this, mode](Scene& editing) { SwitchMode(editing, mode); });
			}
			ImGui::SetItemTooltip("%s", tab.tip);
			ImGui::SameLine();
		}
		ImGui::PopStyleColor();
		ImGui::PopStyleVar(3);

		const ImVec2 stripMax(ImGui::GetItemRectMax().x + 4.0f, ImGui::GetWindowPos().y + ImGui::GetWindowHeight());
		draw->ChannelsSetCurrent(0);
		draw->AddRectFilled(stripMin, stripMax, TabStripColour);
		draw->ChannelsMerge();
		ImGui::Dummy(ImVec2(12.0f, 0.0f));
		ImGui::SameLine();

        ImGui::SetNextItemWidth(220.0f);
        const std::string preview = HasOpenAsset() ? selectedAsset + (HasUnsavedChanges() ? " *" : "") : "(nothing open)";
        if (ImGui::BeginCombo("##AssetSelector", preview.c_str())) {
            if (loadedAssets.empty()) ImGui::TextDisabled("%s", EmptyAssetsHint().c_str());

            for (const auto& asset : loadedAssets) {
                bool isSelected = (selectedAsset == asset);
                ImGui::PushID(asset.c_str());
                if (ImGui::Selectable(asset.c_str(), isSelected)) {
                    Guarded([this, asset](Scene& editing) { OpenAsset(editing, asset); });
                }
                if (ImGui::BeginPopupContextItem("SceneContextMenu")) {
                    //Canvases are named inside the registry, so they are renamed there
                    if (currentMode != EditorMode::UIBuilder) {
                        if (ImGui::MenuItem("Rename...")) BeginAssetName(asset, false);
                        if (ImGui::MenuItem("Duplicate...")) BeginAssetName(asset, true);
                        ImGui::Separator();
                    }
                    if (ImGui::MenuItem("Delete")) {
                        assetToDelete = asset;
                        showDeleteConfirm = true;
                    }
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }

            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("Open an asset. Right-click one in the list to rename, duplicate or delete it");

        ImGui::SameLine();
        ImGui::BeginDisabled(currentMode == EditorMode::GameView);
        if (ImGui::Button("New")) Guarded([this](Scene&) { newAssetPopup = true; });
        ImGui::EndDisabled();

        //The play copy is never saved or undone - Stop returns to the scene being edited
        const bool playing = gameManager.IsPlaying();
        ImGui::SameLine();
        ImGui::BeginDisabled(playing);
        ImGui::BeginDisabled(!HasOpenAsset());
        if (ImGui::Button("Save")) SaveCurrent(scene);
        ImGui::SetItemTooltip("Ctrl+S");
        ImGui::EndDisabled();

        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 3.0f);
        ImGui::BeginDisabled(!CanUndo());
        if (ImGui::Button("Undo")) Undo(scene);
        ImGui::SetItemTooltip("Ctrl+Z");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!CanRedo());
        if (ImGui::Button("Redo")) Redo(scene);
        ImGui::SetItemTooltip("Ctrl+Y / Ctrl+Shift+Z");
        ImGui::EndDisabled();
        ImGui::EndDisabled();

        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 3.0f);
		//Enemies and Attacks modes play a test fight in place of the scene
		const bool testFight = currentMode == EditorMode::EnemyCompendium || currentMode == EditorMode::AttackBuilder;
		if (ShowsScene() || testFight) {
            ImGui::PushStyleColor(ImGuiCol_Button, playing ? ImVec4(0.65f, 0.2f, 0.2f, 1.0f) : ImVec4(0.2f, 0.5f, 0.25f, 1.0f));
			ImGui::BeginDisabled(testFight && !playing && !HasOpenAsset());
            if (ImGui::Button(playing ? "Stop" : testFight ? "Test" : "Play")) {
                if (playing) StopPlaying(scene);
				else if (currentMode == EditorMode::AttackBuilder) attackBuilder->StartTest(gameManager);
                else if (testFight) enemyCompendium->StartTest(gameManager);
                else {
                    sceneEditor->ClearSelection(scene);
                    gameManager.Play();
                    if (!gameManager.GetActiveScene().HasCamera()) SetStatus("No camera in this scene - showing the editor view; the built game needs a CameraAgent");
                }
            }
			ImGui::EndDisabled();
            ImGui::PopStyleColor();
            if (testFight && !playing) ImGui::SetItemTooltip("Try what is open in a fight, unsaved edits included - the setup is in the panel on the left");

			if (playing && !ShowsGameView() && gameManager.GetActiveScene().HasCamera()) {
                ImGui::SameLine();
                if (ImGui::Button(freeCamera ? "Free Cam" : "Game Cam")) ToggleFreeCamera(gameManager.GetActiveScene());
                ImGui::SetItemTooltip("F3 - view through the scene's camera, or pan and zoom freely");
            }
        }
        else if (currentMode == EditorMode::UIBuilder) {
            if (ImGui::Button(showUIBuilderPanel ? "Hide Panel" : "Show Panel")) showUIBuilderPanel = !showUIBuilderPanel;
        }

        //Log and shortcut sheet at the far right
        const float helpWidth = ImGui::CalcTextSize("?").x + ImGui::GetStyle().FramePadding.x * 2.0f;
		const float helpX = ImGui::GetWindowWidth() - helpWidth - ImGui::GetStyle().WindowPadding.x;
		LogButton(helpX - ImGui::GetStyle().ItemSpacing.x);
		ImGui::SameLine(helpX);
        if (ImGui::Button("?")) ImGui::OpenPopup("Shortcuts");
        ImGui::SetItemTooltip("Keyboard and mouse shortcuts");
        ShortcutsPopup();

        ImGui::EndMainMenuBar();
    }
    if (playTint) ImGui::PopStyleColor();

    UnsavedPrompt();
    AssetNamePopup();

    if (showDeleteConfirm) {
        ImGui::OpenPopup("Confirm Delete Scene");
    }

    if (ImGui::BeginPopupModal("Confirm Delete Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Are you sure you want to delete: %s", assetToDelete.c_str());

        if (ImGui::Button("Yes, Delete")) {
            StopPlaying(scene);
            Scene& editing = gameManager.GetActiveScene();
            std::string fullPath = GetPath(assetToDelete);
            //A canvas lives in the registry and in the file it was loaded from, if any
            if (currentMode == EditorMode::UIBuilder) {
                DelusiveUIRegistry& uiRegistry = gameManager.GetUIRegistry();
                if (UICanvas* canvas = uiRegistry.Get(assetToDelete)) {
                    if (canvas == editingCanvas) OpenCanvas(editing, nullptr);
                    fullPath = instance.delusiveLibrary.GetSourceFile(canvas->GetID());
                    uiRegistry.Remove(canvas->GetID());
                }
            }
            //Its editor would still save back to the deleted file
            else if (selectedAsset == assetToDelete) {
                SwitchMode(editing, currentMode);
            }

            std::remove(fullPath.c_str());
            gameManager.GetInstance().delusiveLibrary.RemoveFile(fullPath);
            SetStatus("Deleted " + assetToDelete);
            assetToDelete.clear();
            showDeleteConfirm = false;
            ImGui::CloseCurrentPopup();
            loadedAssets = LoadSceneList();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            assetToDelete.clear();
            showDeleteConfirm = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (newAssetPopup) {
        ImGui::OpenPopup("NewAssetPopup");
        newAssetPopup = false;
    }

    if (ImGui::BeginPopup("NewAssetPopup")) {
        ImGui::InputText("Name", assetNameBuffer, sizeof(assetNameBuffer));
        if (ImGui::Button("Create")) {
            const std::string newName = assetNameBuffer;
            DelusiveUIRegistry& uiRegistry = gameManager.GetUIRegistry();
            if (currentMode == EditorMode::UIBuilder) {
                if (!newName.empty() && !uiRegistry.Exists(newName)) {
                    auto canvas = std::make_unique<UICanvas>(instance);
                    canvas->SetName(newName);
                    UICanvas* created = canvas.get();
                    uiRegistry.Register(std::move(canvas));
                    OpenCanvas(scene, created);

                    assetNameBuffer[0] = '\0';
                    loadedAssets = LoadSceneList();
                    ImGui::CloseCurrentPopup();
                }
            }
            else if (strlen(assetNameBuffer) > 0) {
                loadedAssets.push_back(assetNameBuffer);
                selectedAsset = assetNameBuffer;
                
                std::string sceneName = "New Asset";
                switch (currentMode) {
                case EditorMode::SceneEditor:
                    sceneName = assetNameBuffer;
                    break;
                case EditorMode::AgentEditor:
                case EditorMode::EnemyCompendium:
                    sceneName = "Agent Editing View";
                    break;
                case EditorMode::AnimatorEditor:
                    sceneName = "Animator";
                    break;
				case EditorMode::AttackBuilder:
					sceneName = "Attacks";
					break;
                }

                scene.Clear();
                scene.SetName(sceneName);

                if (currentMode == EditorMode::SceneEditor) {
                    sceneEditor->PopulateNewScene(scene);
                    scene.SaveToFile(GetPath(selectedAsset));
                    sceneEditor->SceneLoaded(scene);
                }
                else if (EditsAgent()) {
                    std::unique_ptr<Agent> agent = currentMode == EditorMode::EnemyCompendium
                        ? enemyCompendium->CreateEnemy(selectedAsset)
                        : std::make_unique<PlayerAgent>(instance);
                    agent->SetName(selectedAsset);
                    agent->SaveToFile(GetPath(selectedAsset));
                    scene.AddAgent(std::move(agent));
					ActiveSceneEditor()->SceneLoaded(scene);
                }
                else if (currentMode == EditorMode::AnimatorEditor) {
                    animatorEditor->Create(GetPath(selectedAsset), selectedAsset);
                }
				else if (currentMode == EditorMode::AttackBuilder) {
					attackBuilder->Create(GetPath(selectedAsset), selectedAsset);
				}

                assetNameBuffer[0] = '\0';
                loadedAssets = LoadSceneList();
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void EngineUI::StopPlaying(Scene& scene) {
    if (!gameManager.IsPlaying()) return;
    //Selection lives by id, but the editor-mode flags it set belong to the play copy
    sceneEditor->ClearSelection(scene);
    gameManager.Stop();
}

void EngineUI::RenderSceneEditor(Scene& scene) {
    sceneEditor->Render(scene, gameManager.IsPlaying());
}

void EngineUI::RenderAgentEditor(Scene& scene) {
	agentEditor->Render(scene, gameManager.IsPlaying());
}

void EngineUI::RenderEnemyCompendium(Scene& scene) {
	const std::string open = HasOpenAsset() ? selectedAsset : "";
	const std::string picked = enemyCompendium->Render(scene, gameManager.IsPlaying(), open);
	if (!picked.empty() && picked != open) Guarded([this, picked](Scene& editing) { OpenAsset(editing, picked); });
}

void EngineUI::RenderAttackBuilder(Scene& scene) {
	const std::string open = HasOpenAsset() ? selectedAsset : "";
	const AttackBuilder::Request request = attackBuilder->Render(scene, gameManager.IsPlaying(), open);
	if (!request.openSet.empty() && request.openSet != open) {
		Guarded([this, asset = request.openSet](Scene& editing) { OpenAsset(editing, asset); });
	}
	if (request.editPose.IsValid()) {
		const std::string file = instance.delusiveLibrary.GetSourceFile(attackBuilder->GetAnimationSet());
		Guarded([this, pose = request.editPose, asset = std::filesystem::path(file).stem().string()](Scene& editing) {
			SwitchMode(editing, EditorMode::AnimatorEditor);
			OpenAsset(editing, asset);
			animatorEditor->SelectBranch(pose);
		});
	}
}

void EngineUI::LogButton(float right) {
	if (!log) return;
	const int errors = log->UnseenErrors();
	char label[32];
	if (errors > 0) std::snprintf(label, sizeof(label), "Log (%d error%s)###Log", errors, errors == 1 ? "" : "s");
	else std::snprintf(label, sizeof(label), "Log###Log");
	ImGui::SameLine(right - ImGui::CalcTextSize(label, nullptr, true).x - ImGui::GetStyle().FramePadding.x * 2.0f);

	if (errors > 0) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
	if (ImGui::Button(label)) showLog = !showLog;
	if (errors > 0) ImGui::PopStyleColor();
	ImGui::SetItemTooltip("Messages and errors from the engine");
}

void EngineUI::RenderAnimatorEditor(Scene&) {
    animatorEditor->Render();
}
