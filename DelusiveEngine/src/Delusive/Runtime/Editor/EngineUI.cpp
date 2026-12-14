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
#include <Delusive/Runtime/Editor/SceneEditor.h>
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

	struct ModeTab {
		EditorMode mode;
		const char* label;
		const char* tip;
	};
	const ModeTab ModeTabs[] = {
		{ EditorMode::SceneEditor, "Scene", "Lay out a level: place agents and systems, then Play" },
		{ EditorMode::AgentEditor, "Agent", "Build one reusable agent (a character or prop), saved as an .agent file" },
		{ EditorMode::AnimatorEditor, "Animator", "Frames, hit/hurt boxes and transitions for a character's animation set" },
		{ EditorMode::UIBuilder, "UI", "Menus and HUD canvases" },
		{ EditorMode::GameView, "Game", "Placeholder - not built yet" },
	};

	//An entry without keys starts a new group
	struct Shortcut {
		const char* keys;
		const char* action;
	};
	const Shortcut ShortcutSheet[] = {
		{ "", "Everywhere" },
		{ "Ctrl+S", "Save" },
		{ "Ctrl+Z", "Undo (scene and animator)" },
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

    currentMode = EditorMode::SceneEditor;
    loadedAssets = LoadSceneList();
}

EngineUI::~EngineUI() = default;

void EngineUI::LinkEditorCamera(CameraAgent* cam) {
    editorCamera = cam;
    sceneEditor->LinkEditorCamera(cam);
}

const char* ViewModeToString(EditorMode mode) {
    switch (mode) {
    case EditorMode::SceneEditor: return "Scene Editor";
    case EditorMode::AgentEditor: return "Agent Editor";
    case EditorMode::AnimatorEditor: return "Animator";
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

    //Modes without an asset folder (UI Builder, Game View) just list nothing
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(AssetFolder(), ec)) {
        if (entry.is_regular_file()) {
            std::string filename = entry.path().stem().string();
            //filter by extension code
            if (entry.path().extension() == ".scene" || entry.path().extension() == ".agent" || entry.path().extension() == ".anim") {
                sceneNames.push_back(filename);
            }
        }
    }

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

    switch (currentMode) {
    case EditorMode::SceneEditor:
        RenderSceneEditor(scene);
        break;
    case EditorMode::AgentEditor:
        RenderAgentEditor(scene);
        break;
    case EditorMode::AnimatorEditor:
        RenderAnimatorEditor(scene);
        break;
    case EditorMode::UIBuilder:
        RenderUIBuilder(scene);
        break;
    case EditorMode::GameView:
        RenderGameView(scene);
        break;
    }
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
    case EditorMode::SceneEditor: {
        const ImGuiID left = Split(ImGuiDir_Left, 0.18f);
        const ImGuiID right = Split(ImGuiDir_Right, 0.34f);
        ImGui::DockBuilderDockWindow(SceneEditor::HierarchyWindow, left);
        ImGui::DockBuilderDockWindow(SceneEditor::InspectorWindow, right);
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
    case EditorMode::AgentEditor:
        ImGui::DockBuilderDockWindow(AgentPanelWindow, Split(ImGuiDir_Right, 0.3f));
        break;
    case EditorMode::UIBuilder:
        ImGui::DockBuilderDockWindow(UIBuilderPanelWindow, Split(ImGuiDir_Right, 0.3f));
        break;
    default:
        break;
    }
    ImGui::DockBuilderFinish(dockID);
}

bool EngineUI::CanUndo() const {
    switch (currentMode) {
    case EditorMode::SceneEditor: return !gameManager.IsPlaying() && sceneEditor->CanUndo();
    case EditorMode::AnimatorEditor: return animatorEditor->CanUndo();
    default: return false;
    }
}

bool EngineUI::CanRedo() const {
    switch (currentMode) {
    case EditorMode::SceneEditor: return !gameManager.IsPlaying() && sceneEditor->CanRedo();
    case EditorMode::AnimatorEditor: return animatorEditor->CanRedo();
    default: return false;
    }
}

void EngineUI::Undo(Scene& scene) {
    if (!CanUndo()) return;
    if (currentMode == EditorMode::SceneEditor) sceneEditor->Undo(scene);
    else if (currentMode == EditorMode::AnimatorEditor) animatorEditor->Undo();
}

void EngineUI::Redo(Scene& scene) {
    if (!CanRedo()) return;
    if (currentMode == EditorMode::SceneEditor) sceneEditor->Redo(scene);
    else if (currentMode == EditorMode::AnimatorEditor) animatorEditor->Redo();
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
		if (ImGui::IsKeyPressed(ImGuiKey_F3, false)) ToggleFreeCamera(scene);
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

    selectedComponent = nullptr;
    animatorEditor->Close();

    scene.Clear();

    switch (mode) {
    case EditorMode::SceneEditor:
        scene.SetName("Scene Editor");
        break;
    case EditorMode::AgentEditor:
        scene.SetName("Agent Editor");
        break;
    case EditorMode::AnimatorEditor:
        scene.SetName("Animator");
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

    loadedAssets = LoadSceneList();
}

void EngineUI::OpenAsset(Scene& scene, const std::string& asset) {
    selectedAsset = asset;
    std::string fullPath = GetPath(asset);
    switch (currentMode) {
    case EditorMode::SceneEditor: {
        scene.LoadFromFile(fullPath);
        sceneEditor->SceneLoaded(scene);
        break;
    }
    case EditorMode::AgentEditor: {
        LoadAgentAsset(scene, fullPath);
        break;
    }
    case EditorMode::AnimatorEditor: {
        animatorEditor->Open(fullPath);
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
    //Every Agent/Component pointer into the old agent dies here
    scene.ClearAgents();
    if (selectedComponent) selectedComponent = nullptr;
    agentSelected = true;

    if (auto agent = Agent::LoadFromFile(path, instance, &scene)) {
        scene.AddAgent(std::move(agent));
    }
    MarkAgentSaved(scene);
    //On failure RenderAgentEditor falls back to a blank PlayerAgent
}

std::string EngineUI::GetPath(std::string fileName) {
    std::string fullPath = "";
    switch (currentMode) {
    case EditorMode::SceneEditor:
        return std::string(SCENE_PATH) + fileName + SCENE_EXT;
    case EditorMode::AgentEditor:
        return std::string(AGENT_PATH) + fileName + AGENT_EXT;
    case EditorMode::AnimatorEditor:
        return std::string(ANIM_PATH) + fileName + ANIM_EXT;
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
	case EditorMode::UIBuilder: return editingCanvas != nullptr;
	case EditorMode::GameView: return false;
	default: return !selectedAsset.empty() && selectedAsset != "None";
	}
}

bool EngineUI::HasUnsavedChanges() {
	if (!HasOpenAsset()) return false;
	switch (currentMode) {
	case EditorMode::SceneEditor: return sceneEditor->IsDirty();
	case EditorMode::AnimatorEditor: return animatorEditor->IsDirty();
	case EditorMode::AgentEditor: {
		std::vector<DelusiveParser::DataBlock> now;
		gameManager.GetActiveScene().CollectBlocks(now);
		return now != agentSaved;
	}
	default: return false;
	}
}

void EngineUI::MarkAgentSaved(Scene& scene) {
	agentSaved.clear();
	scene.CollectBlocks(agentSaved);
}

bool EngineUI::SaveCurrent(Scene& scene) {
	if (!HasOpenAsset() || gameManager.IsPlaying()) return false;

	bool saved = false;
	const std::string savePath = GetPath(selectedAsset);
	switch (currentMode) {
	case EditorMode::SceneEditor: {
		bool reloaded = false;
		saved = scene.SaveToFile(savePath, &reloaded);
		if (saved) {
			//A copy saved under a new name carries fresh ids - its history starts here
			if (reloaded) sceneEditor->SceneLoaded(scene);
			else sceneEditor->SceneSaved(scene);
		}
		break;
	}
	case EditorMode::AgentEditor: {
		if (scene.GetAgents().empty()) break;
		bool remapped = false;
		saved = scene.GetAgents().front()->SaveToFile(savePath, &remapped);
		//Saved as a copy - reload so the live agent carries the copy's fresh ids
		if (saved && remapped) LoadAgentAsset(scene, savePath);
		else if (saved) MarkAgentSaved(scene);
		break;
	}
	case EditorMode::AnimatorEditor:
		saved = animatorEditor->Save(savePath);
		break;
	case EditorMode::UIBuilder:
		//Every canvas goes back to its own .canvas file; new ones get CANVAS_PATH/<name>
		saved = gameManager.GetUIRegistry().SaveAll();
		break;
	default:
		break;
	}
	loadedAssets = LoadSceneList();
	if (!saved) SetStatus("Save failed - see the console", true);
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
		SetStatus("Rename failed - see the console", true);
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
		SetStatus("Duplicate failed - see the console", true);
		return;
	}
	loadedAssets = LoadSceneList();
	SetStatus("Duplicated " + from + " as " + to);
}

void EngineUI::Guarded(std::function<void(Scene&)> action) {
	StopPlaying(gameManager.GetActiveScene());
	if (HasUnsavedChanges()) {
		pendingAction = std::move(action);
		unsavedPrompt = true;
		return;
	}
	action(gameManager.GetActiveScene());
}

bool EngineUI::RequestClose() {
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

			if (currentMode == EditorMode::SceneEditor) sceneEditor->DrawStatusItems(scene);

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
	case EditorMode::SceneEditor: return SCENE_PATH;
	case EditorMode::AgentEditor: return AGENT_PATH;
	case EditorMode::AnimatorEditor: return ANIM_PATH;
	default: return "";
	}
}

std::string EngineUI::EmptyAssetsHint() const {
	if (currentMode == EditorMode::UIBuilder) return "No canvases yet - click New";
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
	if (currentMode != EditorMode::SceneEditor && currentMode != EditorMode::AgentEditor) return;

	const char* title = currentMode == EditorMode::SceneEditor ? "No scene open" : "No agent open";
	const char* hint = currentMode == EditorMode::SceneEditor
		? "Pick one from the list at the top, or click New"
		: "Pick one from the list at the top, or click New - the agent shown here can't be saved";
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
        //Modes as tabs - one click, always in view
        for (const ModeTab& tab : ModeTabs) {
            const ImVec2 size(ImGui::CalcTextSize(tab.label).x, 0.0f);
            if (ImGui::Selectable(tab.label, currentMode == tab.mode, ImGuiSelectableFlags_None, size) && currentMode != tab.mode) {
                const EditorMode mode = tab.mode;
                if (mode == EditorMode::GameView) currentMode = mode;
                else Guarded([this, mode](Scene& editing) { SwitchMode(editing, mode); });
            }
            ImGui::SetItemTooltip("%s", tab.tip);
            ImGui::SameLine();
        }
        ImGui::Separator();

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
        if (currentMode == EditorMode::SceneEditor || currentMode == EditorMode::GameView) {
            ImGui::PushStyleColor(ImGuiCol_Button, playing ? ImVec4(0.65f, 0.2f, 0.2f, 1.0f) : ImVec4(0.2f, 0.5f, 0.25f, 1.0f));
            if (ImGui::Button(playing ? "Stop" : "Play")) {
                if (playing) StopPlaying(scene);
                else {
                    sceneEditor->ClearSelection(scene);
                    gameManager.Play();
                    if (!gameManager.GetActiveScene().HasCamera()) SetStatus("No camera in this scene - showing the editor view; the built game needs a CameraAgent");
                }
            }
            ImGui::PopStyleColor();

            if (playing && gameManager.GetActiveScene().HasCamera()) {
                ImGui::SameLine();
                if (ImGui::Button(freeCamera ? "Free Cam" : "Game Cam")) ToggleFreeCamera(gameManager.GetActiveScene());
                ImGui::SetItemTooltip("F3 - view through the scene's camera, or pan and zoom freely");
            }
        }
        else if (currentMode == EditorMode::UIBuilder) {
            if (ImGui::Button(showUIBuilderPanel ? "Hide Panel" : "Show Panel")) showUIBuilderPanel = !showUIBuilderPanel;
        }

        //Shortcut sheet at the far right
        const float helpWidth = ImGui::CalcTextSize("?").x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SameLine(ImGui::GetWindowWidth() - helpWidth - ImGui::GetStyle().WindowPadding.x);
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
                    sceneName = "Agent Editing View";
                    break;
                case EditorMode::AnimatorEditor:
                    sceneName = "Animator";
                    break;
                }

                scene.Clear();
                scene.SetName(sceneName);

                if (currentMode == EditorMode::SceneEditor) {
                    sceneEditor->PopulateNewScene(scene);
                    scene.SaveToFile(GetPath(selectedAsset));
                    sceneEditor->SceneLoaded(scene);
                }
                else if (currentMode == EditorMode::AgentEditor) {
                    auto agent = std::make_unique<PlayerAgent>(instance);
                    agent->SetName(selectedAsset);
                    agent->SaveToFile(GetPath(selectedAsset));
                    scene.AddAgent(std::move(agent));
                    MarkAgentSaved(scene);
                }
                else if (currentMode == EditorMode::AnimatorEditor) {
                    animatorEditor->Create(GetPath(selectedAsset), selectedAsset);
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
    //Mouse stuff
    if (!ImGui::GetIO().WantCaptureMouse) {
        float mouseX, mouseY;
        SDL_GetMouseState(&mouseX, &mouseY);
        glm::vec2 worldMouse = ScreenToWorld2D((int)mouseX, (int)mouseY, instance.renderer.GetProjection());
        bool mouseDown = SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK;

        //The agent is created further down on the first frame after switching modes
        if (!scene.GetAgents().empty()) {
            Agent& agent = *scene.GetAgents().front();

            //Collider handles win over dragging whatever sits underneath them
            isDraggingCollider = false;
            for (auto& comp : agent.GetComponents()) {
                if (auto* collider = dynamic_cast<ColliderComponent*>(comp.get())) {
                    collider->HandleMouse(worldMouse, mouseDown);
                    isDraggingCollider |= collider->IsDraggingHandle();
                }
            }
            for (auto& comp : agent.GetComponents()) {
                if (isDraggingCollider) break;
                if (!dynamic_cast<ColliderComponent*>(comp.get())) comp->HandleMouse(worldMouse, mouseDown);
            }
        }
    }

    float topBarHeight = ImGui::GetFrameHeight();
    /*
    * OLD BEFORE REDOCKABLES
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.7f, topBarHeight), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetIO().DisplaySize.x * 0.3f, ImGui::GetIO().DisplaySize.y - topBarHeight), ImGuiCond_Always);
    ImGui::Begin("Agent Editor Panel", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
    */

    ImGui::Begin(AgentPanelWindow);

    auto& agents = scene.GetAgents();
    if (agents.empty()) {
        scene.AddAgent(std::make_unique<PlayerAgent>(instance));
    }

    Agent& agent = *scene.GetAgents().front();

    if (ImGui::BeginChild("Component List", ImVec2(ImGui::GetContentRegionAvail().x * 0.5f, 0), true)) {
        if (ImGui::Selectable(agent.GetName().c_str(), agentSelected)) {
            if(selectedComponent) selectedComponent->SetEditorMode(false);
            selectedComponent = nullptr;
            agentSelected = true;
        } 

        if (ImGui::BeginPopupContextItem("AgentContext")) { 
            if (ImGui::BeginMenu("Add")) { 
                if (ImGui::MenuItem("Sprite")) {
                    selectedComponent = agent.AddComponent<SpriteComponent>();
                    agentSelected = false;
                }
                if (ImGui::BeginMenu("Collider")) {
                    if (ImGui::MenuItem("Solid")) {
                        selectedComponent = agent.AddComponent<SolidCollider>();
                        agentSelected = false;
                    }
                    if (ImGui::MenuItem("Hitbox")) {
                        selectedComponent = agent.AddComponent<HitboxCollider>();
                        agentSelected = false;
                    }
                    if (ImGui::MenuItem("Hurtbox")) {
                        selectedComponent = agent.AddComponent<HurtboxCollider>();
                        agentSelected = false;
                    }
                    if (ImGui::MenuItem("Trigger")) {
                        selectedComponent = agent.AddComponent<TriggerCollider>();
                        agentSelected = false;
                    }
                    ImGui::EndMenu();
                }

                if (ImGui::MenuItem("Animator")) {
                    selectedComponent = agent.AddComponent<AnimatorComponent>();
                    agentSelected = false;
                }
                if (ImGui::MenuItem("Stats")) {
                    selectedComponent = agent.AddComponent<StatsComponent>();
                    agentSelected = false;
                }
                ImGui::EndMenu();
            }
            ImGui::EndPopup();
        }

        int i = 0;
        ImGui::Indent();
        for (const auto& comp : agent.GetComponents()) {
            ImGui::PushID(i);
            bool isSelected = (selectedComponent == comp.get());
            if (ImGui::Selectable(comp->GetName().c_str(), isSelected)) {
				if (selectedComponent) selectedComponent->SetEditorMode(false);
                selectedComponent = comp.get();
				selectedComponent->SetEditorMode(true);
                agentSelected = false;
            }

            if (ImGui::BeginPopupContextItem("ComponentContext")) {
                if (ImGui::MenuItem("Remove")) {
                    agent.RemoveComponentByPointer(comp.get());
                    if (selectedComponent == comp.get()) {
                        selectedComponent = nullptr;
                        agentSelected = true;
                    }
                    ImGui::EndPopup();
                    ImGui::PopID();
                    break;
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
            ++i;
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    if (ImGui::BeginChild("Component Inspector", ImVec2(0, 0), true)) {
        ImGui::Text("Inspector");
        ImGui::Separator();
        ImGui::Separator();

        if (agentSelected) {
            char nameBuffer[64];
            std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", agent.GetName().c_str());
            ImGui::Text("Name");
            ImGui::SameLine();
            if (ImGui::InputText("##nameInput", nameBuffer, sizeof(nameBuffer))) {
                if (strlen(nameBuffer) > 0) {
                    agent.SetName(std::string(nameBuffer));
                }
                else {
                    // Restore or ignore empty name
                    std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", agent.GetName().c_str());
                }
            }

            ImGui::Text("Description");
            ImGui::InputTextMultiline("##descInput", descBuffer, sizeof(descBuffer), ImVec2(-1, 60));


            ImGui::Text("\nTransform");
            ImGui::Separator();
            ImGui::Text("Position: ");
            ImGui::SameLine();
            glm::vec2 pos = agent.GetTransform().position;
            if (ImGui::DragFloat2("##position", glm::value_ptr(pos), 1.0f)) {
                agent.SetPosition(pos);
            }

            ImGui::Text("Rotation: ");
            ImGui::SameLine();
            float rot = agent.GetTransform().rotation;
            if (ImGui::DragFloat("##rotation", &rot, 0.1f)) {
                agent.SetRotation(rot);
            }

            ImGui::Text("Scale:    ");
            ImGui::SameLine();
            glm::vec2 scale = agent.GetTransform().scale;
            if (ImGui::DragFloat2("##scale", glm::value_ptr(scale), 0.1f)) {
                agent.SetScale(scale);
            }
        }
        else if (selectedComponent) {
            //ImGui::Text("%s", selectedComponent->GetName());
            selectedComponent->DrawImGui();
        }
        else {
            ImGui::Text("No component selected.");
        }
    }
    ImGui::EndChild();

    ImGui::End();
}

void EngineUI::RenderAnimatorEditor(Scene&) {
    animatorEditor->Render();
}

void EngineUI::RenderGameView(Scene& scene) {
    //TODO
}