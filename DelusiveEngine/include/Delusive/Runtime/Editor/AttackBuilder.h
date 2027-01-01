#pragma once
#include <Delusive/Runtime/Animation/AnimationSet.h>
#include <Delusive/Runtime/Combat/AttackSet.h>
#include <Delusive/Runtime/Core/DelusiveInstance.h>
#include <Delusive/Runtime/Editor/EditHistory.h>
#include <imgui/imgui.h>
#include <memory>
#include <string>
#include <vector>

class Agent;
class GameManager;
class Scene;

//The editor's Attacks mode: one attack set as a map of its combos. Every attack is a card
//showing its poses, placed left to right from Start; the lines are the presses that lead
//there. Selecting a card plays the whole combo through it, pose by pose.
class AttackBuilder {
public:
	static constexpr const char* ListWindow = "Attack sets###AttackList";
	static constexpr const char* MapWindow = "Combo map###AttackMap";
	static constexpr const char* PreviewWindow = "Preview###AttackPreview";
	static constexpr const char* InspectorWindow = "Attack###AttackInspector";

	explicit AttackBuilder(DelusiveInstance&);
	~AttackBuilder();

	//Files
	bool Open(const std::string& path);
	bool Save(const std::string& path);
	bool Create(const std::string& path, const std::string& name);
	void Close();
	bool HasSet() const { return set != nullptr; }
	bool IsDirty() const { return dirty; }
	void SetFiles(const std::vector<std::string>& names) { files = names; }

	//The top bar's Undo/Redo and their shortcuts land here
	void Undo();
	void Redo();
	bool CanUndo() const { return set && (history.CanUndo() || pendingChange); }
	bool CanRedo() const { return set && history.CanRedo(); }

	//What was clicked that only EngineUI can do: open another set, or a pose in the Animator
	struct Request {
		std::string openSet;
		UUID editPose;
	};
	Request Render(Scene&, bool playing, const std::string& open);
	//Plays the set being edited, unsaved edits included, against a dummy or an enemy
	void StartTest(GameManager&);
	const UUID& GetAnimationSet() const { return set->animationSet; }

private:
	//Where an attack sits on the map; Start is the card with an invalid id
	struct Card {
		UUID id;
		UUID parent;
		int column = 0;
		int row = 0;
		bool reached = true;
		ImVec2 min{ 0.0f, 0.0f };
		ImVec2 max{ 0.0f, 0.0f };
	};

	//A follow-up being added from a card: to an existing attack, a given pose, or neither yet
	struct NewLink {
		UUID from;
		UUID to;
		UUID pose;
		DelusiveAttacks::Press press = DelusiveAttacks::Press::Light;
		DelusiveAttacks::Variant variant = DelusiveAttacks::Variant::Normal;
	};

	DelusiveInstance& instance;
	std::unique_ptr<DelusiveAttacks::Set> set;
	//The animation set the poses come from
	DelusiveAnimation::Set poses;
	std::vector<std::string> files;
	EditHistory<DelusiveAttacks::Set> history;
	bool dirty = false;
	//An edit not committed to history yet - it commits once nothing is being dragged or typed
	bool pendingChange = false;

	UUID selected;
	//Scrolls the map to an attack just added
	bool showSelected = false;
	std::vector<Card> cards;
	float poseSize = 60.0f;
	NewLink newLink;
	bool openLinkPopup = false;

	//Preview of the combo through the selected attack
	std::vector<UUID> route;
	bool previewing = true;
	bool showBoxes = true;
	float previewTick = 0.0f;

	//Test fight
	UUID target;
	UUID liveAttack;
	//Middle of the preview on screen (-1 to 1, y up), where the test fight is shown
	glm::vec2 viewCentre = { 0.0f, 0.0f };

	//Edits
	void Touch() { dirty = pendingChange = true; }
	void SettleEdits();
	void Restore(const DelusiveAttacks::Set&);
	void LinkPoses();
	DelusiveAttacks::Attack* FindAttack(const UUID&);
	DelusiveAttacks::Attack& AddAttack(const UUID& pose, const std::string& wantedName = "");
	void DeleteAttack(const UUID&);
	//A copy reached by the same press as the original, under the first variant that is free
	void MakeVariant(const UUID&);
	void BeginLink(const UUID& from, const UUID& to, const UUID& pose);
	void FinishLink(const UUID& to);

	//Combo map
	void PlaceCards();
	//Returns the size of the whole map
	ImVec2 MeasureCards(const ImVec2& origin);
	Card* FindCard(const UUID&);
	void DrawLinks(const Card&);
	void DrawCard(const Card&, bool playing);
	void LinkPopup();

	//Panels
	void ListPanel(const std::string& open, bool playing, Request&);
	void TestSection();
	void UnusedPoses();
	void MapPanel(bool playing);
	void InspectorPanel(Request&);
	void LinkList(std::vector<DelusiveAttacks::Link>&);
	void PoseWarnings(const DelusiveAttacks::Attack&, const DelusiveAnimation::Branch&);
	void PreviewPanel();

	//Preview
	void BuildRoute();
	//Ticks the combo spends in the route's attack before the next press takes over
	int StepTicks(size_t step) const;
	const DelusiveAttacks::Link* RouteLink(size_t step) const;
	//A pose at the size and place it has in the game, every pose on the same spot
	void DrawStage(const DelusiveAnimation::Frame&, const ImVec2& min, const ImVec2& max) const;

	//Test fight
	std::unique_ptr<Agent> CreatePlayer(Scene&) const;
	std::unique_ptr<Agent> CreateTarget(Scene&) const;
};
