#pragma once
#include <Delusive/Runtime/Core/DelusiveInstance.h>
#include <memory>
#include <string>
#include <vector>

class Agent;
class Scene;
class SceneEditor;
class GameManager;

//The editor's Enemies mode: every enemy agent file as a compendium entry, the agent
//panels for the one open, a test fight against the player, and new behaviour scripts
//written from a starter file.
class EnemyCompendium {
public:
	static constexpr const char* ListWindow = "Enemies###EnemyCompendium";

	explicit EnemyCompendium(DelusiveInstance&);
	~EnemyCompendium();

	SceneEditor& GetEditor() { return *editor; }

	//Re-reads the agents folder; returns the enemy names, without the extension
	std::vector<std::string> Refresh();
	//A new enemy with a sprite, hurtbox, pathfinding and an empty script slot, ready to save
	std::unique_ptr<Agent> CreateEnemy(const std::string& name);

	//Draws the list and the open enemy's panels; returns an entry clicked to open, or empty
	std::string Render(Scene&, bool playing, const std::string& open);
	//Plays the enemy being edited against the player, in an empty arena or a chosen scene
	void StartTest(GameManager&);

private:
	struct Entry {
		std::string name;
		std::string description;
		std::string script;
		std::string sprite;
		int health = 0;
	};

	DelusiveInstance& instance;
	std::unique_ptr<SceneEditor> editor;
	std::vector<Entry> entries;

	//Test fight
	std::vector<std::string> arenas;
	int arena = 0;
	int testCount = 1;
	float testDistance = 4.0f;
	bool showLabels = true;

	//New script popup
	char scriptName[64] = "";
	bool openScriptPopup = false;
	std::string scriptResult;

	void ListPanel(const std::string& open, bool playing, std::string& picked);
	void TestSection(bool playing);
	void ScriptSection();
	void ScriptPopup();
	//Why a new script name can't be used, or empty when it can
	std::string ScriptNameProblem(const std::string& name) const;
	bool WriteScript(const std::string& name);
	//Each enemy's script state and health, over it in the view
	void DrawLabels(Scene&);
};
