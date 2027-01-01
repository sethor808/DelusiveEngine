#include <Delusive/Runtime/Combat/AttackSet.h>
#include <Delusive/Runtime/Core/DelusiveLibrary.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <algorithm>
#include <iostream>
#include <iterator>
#include <sstream>

namespace DelusiveAttacks {

	namespace {
		const char* const PressKeys[] = { "light", "heavy" };
		const char* const VariantKeys[] = { "normal", "forward", "back", "pause" };

		//Unknown text keeps the first entry
		template<typename T, size_t Count>
		T FromKey(const std::string& text, const char* const (&keys)[Count]) {
			const auto found = std::find(std::begin(keys), std::end(keys), text);
			return found == std::end(keys) ? T{} : static_cast<T>(found - std::begin(keys));
		}

		//One field list per block, for both saving and loading
		void Describe(Set& set, PropertyRegistry& fields) {
			fields.category = "AttackSet";
			fields.Register("id", &set.id);
			fields.Register("name", &set.name);
			fields.Register("animationSet", &set.animationSet);
		}

		void Describe(Attack& attack, PropertyRegistry& fields) {
			fields.category = "Attack";
			fields.Register("id", &attack.id);
			fields.Register("name", &attack.name);
			fields.Register("pose", &attack.pose);
			fields.Register("damage", &attack.damage);
			fields.Register("hold", &attack.hold);
			fields.Register("recovery", &attack.recovery);
			fields.Register("hitStop", &attack.hitStop);
		}

		void Describe(Link& link, PropertyRegistry& fields) {
			fields.category = "AttackLink";
			fields.Register("id", &link.id);
			fields.Register("target", &link.target);
		}

		template<typename T>
		DelusiveParser::DataBlock ToBlock(T value) {
			DelusiveParser::DataBlock block;
			PropertyRegistry fields;
			Describe(value, fields);
			fields.Serialize(block);
			block.id = value.id;
			return block;
		}

		template<typename T>
		T FromBlock(const DelusiveParser::DataBlock& block) {
			T value;
			PropertyRegistry fields;
			Describe(value, fields);
			fields.Deserialize(block);
			value.id = block.id;
			return value;
		}

		std::string Value(const DelusiveParser::DataBlock& block, const std::string& key) {
			const auto found = block.properties.find(key);
			return found == block.properties.end() ? "" : found->second;
		}

		template<typename T>
		std::string JoinIDs(const std::vector<T>& items) {
			std::string out;
			for (const T& item : items) out += (out.empty() ? "" : " ") + item.id.ToString();
			return out;
		}

		//The blocks an id list names, skipping any the library doesn't have
		std::vector<const DelusiveParser::DataBlock*> Owned(const DelusiveLibrary& library, const DelusiveParser::DataBlock& block, const std::string& key) {
			std::vector<const DelusiveParser::DataBlock*> owned;
			std::istringstream ids(Value(block, key));
			std::string token;
			while (ids >> token) {
				UUID id;
				id.FromString(token);
				if (const DelusiveParser::DataBlock* found = library.Find(id)) owned.push_back(found);
				else std::cerr << "[AttackSet] Missing block " << token << " in " << key << std::endl;
			}
			return owned;
		}

		void WriteLinks(const std::vector<Link>& links, std::vector<DelusiveParser::DataBlock>& out) {
			for (const Link& link : links) {
				DelusiveParser::DataBlock block = ToBlock(link);
				block.properties["press"] = PressKeys[static_cast<int>(link.press)];
				block.properties["variant"] = VariantKeys[static_cast<int>(link.variant)];
				out.push_back(std::move(block));
			}
		}

		std::vector<Link> ReadLinks(const DelusiveLibrary& library, const DelusiveParser::DataBlock& owner, const std::string& key) {
			std::vector<Link> links;
			for (const DelusiveParser::DataBlock* block : Owned(library, owner, key)) {
				Link link = FromBlock<Link>(*block);
				link.press = FromKey<Press>(Value(*block, "press"), PressKeys);
				link.variant = FromKey<Variant>(Value(*block, "variant"), VariantKeys);
				links.push_back(link);
			}
			return links;
		}
	}

	int Set::Find(const UUID& attackID) const {
		const auto found = std::find_if(attacks.begin(), attacks.end(), [&attackID](const Attack& a) { return a.id == attackID; });
		return found == attacks.end() ? -1 : static_cast<int>(found - attacks.begin());
	}

	int Set::Find(const std::string& attackName) const {
		const auto found = std::find_if(attacks.begin(), attacks.end(), [&attackName](const Attack& a) { return a.name == attackName; });
		return found == attacks.end() ? -1 : static_cast<int>(found - attacks.begin());
	}

	const std::vector<Link>& Set::LinksFrom(const UUID& attackID) const {
		const int index = Find(attackID);
		return index < 0 ? openers : attacks[index].links;
	}

	std::vector<Link>& Set::LinksFrom(const UUID& attackID) {
		const int index = Find(attackID);
		return index < 0 ? openers : attacks[index].links;
	}

	const Link* Set::FindLink(const std::vector<Link>& links, Press press, Variant variant) {
		for (const Link& link : links) {
			if (link.press == press && link.variant == variant) return &link;
		}
		return nullptr;
	}

	void Set::ToBlocks(std::vector<DelusiveParser::DataBlock>& out) const {
		DelusiveParser::DataBlock setBlock = ToBlock(*this);
		setBlock.properties["openers"] = JoinIDs(openers);
		setBlock.properties["attacks"] = JoinIDs(attacks);
		out.push_back(std::move(setBlock));
		WriteLinks(openers, out);

		for (const Attack& attack : attacks) {
			DelusiveParser::DataBlock block = ToBlock(attack);
			block.properties["links"] = JoinIDs(attack.links);
			out.push_back(std::move(block));
			WriteLinks(attack.links, out);
		}
	}

	bool Set::FromLibrary(const DelusiveLibrary& library, const UUID& setID) {
		const DelusiveParser::DataBlock* setBlock = library.Find(setID);
		if (!setBlock || setBlock->category != "AttackSet") {
			std::cerr << "[AttackSet] No attack set " << setID.ToString() << std::endl;
			return false;
		}

		Set loaded = FromBlock<Set>(*setBlock);
		loaded.openers = ReadLinks(library, *setBlock, "openers");
		for (const DelusiveParser::DataBlock* block : Owned(library, *setBlock, "attacks")) {
			Attack attack = FromBlock<Attack>(*block);
			attack.links = ReadLinks(library, *block, "links");
			loaded.attacks.push_back(std::move(attack));
		}
		*this = std::move(loaded);
		return true;
	}

	bool Set::LoadFromFile(const std::string& path, DelusiveLibrary& library) {
		if (!library.LoadFile(path)) return false;
		for (const DelusiveParser::DataBlock* block : library.ListFile(path)) {
			if (block->category == "AttackSet") return FromLibrary(library, block->id);
		}
		std::cerr << "[AttackSet] No AttackSet block in " << path << std::endl;
		return false;
	}

	bool Set::SaveToFile(const std::string& path, DelusiveLibrary& library) {
		std::vector<DelusiveParser::DataBlock> blocks;
		ToBlocks(blocks);

		DelusiveLibrary::IDRemap remap;
		if (!library.WriteFile(path, std::move(blocks), &remap)) return false;

		//Saved as a copy - carry on with the copy's fresh ids
		const auto fresh = remap.find(id);
		return fresh == remap.end() || FromLibrary(library, UUID(fresh->second));
	}
}
