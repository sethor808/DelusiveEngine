#pragma once
#include <Delusive/Runtime/Core/DelusiveParser.h>
#include <Delusive/Runtime/Core/UUID.h>
#include <string>
#include <vector>

//One weapon's or enemy's attacks and how they chain, in the flat block format.
//
//File layout - one .attacks per weapon or enemy:
//  [AttackSet <id>]   name, animationSet, openers=<id> <id>, attacks=<id> <id>
//  [Attack <id>]      name, pose, damage, hold, recovery, hitStop, links=<id> <id>
//  [AttackLink <id>]  target, press, variant
//
//A pose is a branch of the animation set, linked by id. Art and hitboxes stay in the .anim,
//so a chain can be retimed or reordered without touching a drawing.
class DelusiveLibrary;

namespace DelusiveAttacks {

	enum class Press {
		Light,
		Heavy
	};

	//Lets one press lead to different attacks. The most specific match wins, Normal is the fallback
	enum class Variant {
		Normal,
		Forward, //Stick held the way the attacker faces
		Back,
		Pause    //Pressed late in the recovery
	};

	constexpr int PRESS_COUNT = 2;
	constexpr int VARIANT_COUNT = 4;

	struct Link {
		UUID id = UUID::GenerateRandom();
		UUID target;
		Press press = Press::Light;
		Variant variant = Variant::Normal;
	};

	//Times are game ticks at DELUSIVE_TICKS_PER_SECOND
	struct Attack {
		UUID id = UUID::GenerateRandom();
		std::string name = "New Attack";
		UUID pose;
		int damage = 1;
		int hold = 8;      //Committed: nothing cancels it
		int recovery = 9;  //Follow-ups, dodges and weapon swaps cancel it
		int hitStop = 3;   //World freeze when it lands
		std::vector<Link> links;

		int Length() const { return hold + recovery; }
		//First tick a follow-up counts as paused: the later half of the recovery
		int PauseStart() const { return hold + (recovery + 1) / 2; }
	};

	struct Set {
		UUID id = UUID::GenerateRandom();
		std::string name = "New Attack Set";
		UUID animationSet;
		//What each press does when not attacking
		std::vector<Link> openers;
		std::vector<Attack> attacks;

		//Index into attacks, or -1
		int Find(const UUID& attackID) const;
		int Find(const std::string& attackName) const;
		//The links out of an attack, or the openers for an id that isn't one
		std::vector<Link>& LinksFrom(const UUID& attackID);
		const std::vector<Link>& LinksFrom(const UUID& attackID) const;

		static const Link* FindLink(const std::vector<Link>& links, Press press, Variant variant);

		void ToBlocks(std::vector<DelusiveParser::DataBlock>& out) const;
		//Leaves this set untouched on failure
		bool FromLibrary(const DelusiveLibrary& library, const UUID& setID);
		//Re-reads the file, discarding unsaved edits
		bool LoadFromFile(const std::string& path, DelusiveLibrary& library);
		bool SaveToFile(const std::string& path, DelusiveLibrary& library);
	};
}
