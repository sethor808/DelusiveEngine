#include <Delusive/Runtime/Editor/AttackBuilder.h>
#include <Delusive/Runtime/Agents/CameraAgent.h>
#include <Delusive/Runtime/Agents/EnemyAgent.h>
#include <Delusive/Runtime/Agents/PlayerAgent.h>
#include <Delusive/Runtime/Collision/HurtboxCollider.h>
#include <Delusive/Runtime/Components/DelusiveComponents.h>
#include <Delusive/Runtime/Core/GameManager.h>
#include <Delusive/Runtime/Scene/Scene.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Runtime/Utils/PropertyDraw.h>
#include <Delusive/Internal/Rendering/DelusiveRenderer.h>
#include <imgui/imgui_internal.h>
#include <glm/glm.hpp>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <functional>

using DelusiveAttacks::Attack;
using DelusiveAttacks::Link;
using DelusiveAttacks::Press;
using DelusiveAttacks::Variant;
using DelusiveAttacks::PRESS_COUNT;
using DelusiveAttacks::VARIANT_COUNT;
using DelusiveAnimation::Branch;
using DelusiveAnimation::Frame;

namespace {
	const char* const PressNames[] = { "Light", "Heavy" };
	const char* const VariantNames[] = { "Plain", "Holding forward", "Holding back", "After a pause" };
	const char* const VariantLabels[] = { "", " + forward", " + back", ", pause" };
	const ImU32 PressColours[] = { IM_COL32(110, 185, 255, 255), IM_COL32(255, 160, 80, 255) };

	const ImU32 CardColour = IM_COL32(40, 42, 50, 255);
	//Light enough for dark drawings to read on
	const ImU32 PoseBackdrop = IM_COL32(112, 118, 134, 255);
	const ImU32 CardBorder = IM_COL32(86, 92, 110, 255);
	const ImU32 SelectedColour = IM_COL32(255, 190, 70, 255);
	const ImU32 LiveColour = IM_COL32(90, 220, 110, 255);
	const ImU32 TextColour = IM_COL32(230, 230, 230, 255);
	const ImU32 DimText = IM_COL32(160, 164, 176, 255);
	const ImU32 HitColour = IM_COL32(212, 83, 126, 255);
	const ImU32 HurtColour = IM_COL32(55, 138, 221, 255);
	const ImVec4 WarningColour(1.0f, 0.7f, 0.3f, 1.0f);

	constexpr int MaxCardPoses = 4;
	constexpr float CardPadding = 8.0f;
	constexpr float BarHeight = 5.0f;
	constexpr float PlusSize = 24.0f;
	constexpr float RowGap = 42.0f;
	constexpr float DummyDistance = 0.9f;
	constexpr int DummyHealth = 9999;
	constexpr float TestZoom = 1.8f;

	float Seconds(int ticks) {
		return ticks * DELUSIVE_TICK_SECONDS;
	}

	std::string LinkLabel(const Link& link) {
		return std::string(PressNames[static_cast<int>(link.press)]) + VariantLabels[static_cast<int>(link.variant)];
	}

	//Dim text that wraps to the panel
	void Hint(const char* text) {
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
		ImGui::TextWrapped("%s", text);
		ImGui::PopStyleColor();
	}

	void Warning(const char* text) {
		ImGui::PushStyleColor(ImGuiCol_Text, WarningColour);
		ImGui::TextWrapped("%s", text);
		ImGui::PopStyleColor();
	}

	//A frame's image fitted into a rect
	void DrawThumb(ImDrawList* draw, DelusiveRenderer& renderer, const Frame& frame, const ImVec2& min, const ImVec2& max) {
		if (frame.texturePath.empty()) return;
		const unsigned int texture = renderer.GetTexture(frame.texturePath);
		const glm::ivec2 size = renderer.GetTextureSize(frame.texturePath);
		if (!texture || size.x <= 0 || size.y <= 0) return;

		const float scale = std::min((max.x - min.x) / size.x, (max.y - min.y) / size.y);
		const ImVec2 half(size.x * scale * 0.5f, size.y * scale * 0.5f);
		const ImVec2 centre((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
		draw->AddRectFilled(min, max, PoseBackdrop);
		draw->AddImage(ImTextureRef(static_cast<ImTextureID>(texture)), ImVec2(centre.x - half.x, centre.y - half.y),
			ImVec2(centre.x + half.x, centre.y + half.y), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
	}

	//A clickable pose with its name under it
	bool PoseTile(DelusiveRenderer& renderer, const Branch& branch, float size, bool picked) {
		const float height = size + ImGui::GetTextLineHeight();
		const ImVec2 min = ImGui::GetCursorScreenPos();
		const ImVec2 max(min.x + size, min.y + height);
		const bool clicked = ImGui::InvisibleButton("pose", ImVec2(size, height));
		ImGui::SetItemTooltip("%s", branch.name.c_str());

		ImDrawList* draw = ImGui::GetWindowDrawList();
		draw->AddRectFilled(min, max, CardColour, 4.0f);
		if (!branch.frames.empty()) DrawThumb(draw, renderer, branch.frames.front(), min, ImVec2(max.x, min.y + size));
		draw->PushClipRect(min, max, true);
		draw->AddText(ImVec2(min.x + 3.0f, min.y + size), TextColour, branch.name.c_str());
		draw->PopClipRect();
		draw->AddRect(min, max, picked || ImGui::IsItemHovered() ? SelectedColour : CardBorder, 4.0f);
		return clicked;
	}

	//Wraps the next tile onto a new line when the row is full
	void NextTile(float size) {
		ImGui::SameLine();
		if (ImGui::GetContentRegionAvail().x < size) ImGui::NewLine();
	}

	//Every pose of the set as a grid; true on the frame one is clicked
	bool PoseGrid(DelusiveRenderer& renderer, const DelusiveAnimation::Set& poses, UUID& pose) {
		constexpr float TileSize = 84.0f;
		bool clicked = false;
		ImGui::BeginChild("poses", ImVec2(460.0f, 220.0f), ImGuiChildFlags_Borders);
		for (const Branch& branch : poses.branches) {
			ImGui::PushID(&branch);
			if (PoseTile(renderer, branch, TileSize, branch.id == pose)) {
				pose = branch.id;
				clicked = true;
			}
			ImGui::PopID();
			NextTile(TileSize);
		}
		if (poses.branches.empty()) Hint("No poses yet - draw them in the Animator, one branch per attack");
		ImGui::EndChild();
		return clicked;
	}

	bool TickField(const char* label, int& ticks, int least, const char* tip) {
		char format[48];
		std::snprintf(format, sizeof(format), "%%d ticks (%.2f s)", Seconds(ticks));
		const bool changed = ImGui::DragInt(label, &ticks, 0.2f, least, 600, format, ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip("%s", tip);
		return changed;
	}

	//The pose on screen a number of ticks in; the last one holds
	const Frame* FrameAt(const Branch* branch, int tick) {
		if (!branch || branch->frames.empty()) return nullptr;
		for (const Frame& frame : branch->frames) {
			if (tick < frame.ticks) return &frame;
			tick -= frame.ticks;
		}
		return &branch->frames.back();
	}

	//The first press and variant not leading anywhere yet; false when all are taken
	bool FirstFree(const std::vector<Link>& links, Press& press, Variant& variant, int variants) {
		for (int v = 0; v < variants; ++v) {
			for (int p = 0; p < PRESS_COUNT; ++p) {
				if (DelusiveAttacks::Set::FindLink(links, static_cast<Press>(p), static_cast<Variant>(v))) continue;
				press = static_cast<Press>(p);
				variant = static_cast<Variant>(v);
				return true;
			}
		}
		return false;
	}

	//Nothing has been played yet at Start, so there is no pause to follow
	int VariantsFrom(const UUID& from) {
		return from.IsValid() ? VARIANT_COUNT : VARIANT_COUNT - 1;
	}
}

AttackBuilder::AttackBuilder(DelusiveInstance& instance)
	: instance(instance) {
}

AttackBuilder::~AttackBuilder() = default;

#pragma region Files

bool AttackBuilder::Open(const std::string& path) {
	Close();
	auto loaded = std::make_unique<DelusiveAttacks::Set>();
	if (!loaded->LoadFromFile(path, instance.delusiveLibrary)) return false;

	set = std::move(loaded);
	LinkPoses();
	history.Reset(*set);
	if (!set->openers.empty()) selected = set->openers.front().target;
	return true;
}

bool AttackBuilder::Save(const std::string& path) {
	if (!set || !set->SaveToFile(path, instance.delusiveLibrary)) return false;
	dirty = false;
	return true;
}

bool AttackBuilder::Create(const std::string& path, const std::string& name) {
	Close();
	set = std::make_unique<DelusiveAttacks::Set>();
	set->name = name;
	//Most sets animate the same character, so start with the first one
	const auto& animationSets = instance.delusiveLibrary.List("AnimationSet");
	if (!animationSets.empty()) set->animationSet = animationSets.front()->id;
	LinkPoses();
	history.Reset(*set);
	return Save(path);
}

void AttackBuilder::Close() {
	set.reset();
	poses = DelusiveAnimation::Set();
	dirty = pendingChange = false;
	selected = UUID();
	cards.clear();
	route.clear();
	openLinkPopup = false;
	previewTick = 0.0f;
}

void AttackBuilder::LinkPoses() {
	if (!set->animationSet.IsValid() || !poses.FromLibrary(instance.delusiveLibrary, set->animationSet)) poses = DelusiveAnimation::Set();
}

#pragma endregion

#pragma region Edits

void AttackBuilder::SettleEdits() {
	if (!pendingChange || ImGui::IsAnyItemActive()) return;
	history.Commit(*set);
	pendingChange = false;
}

void AttackBuilder::Restore(const DelusiveAttacks::Set& state) {
	const UUID animationSet = set->animationSet;
	*set = state;
	if (set->animationSet != animationSet) LinkPoses();
	if (set->Find(selected) < 0) selected = UUID();
	dirty = true;
}

void AttackBuilder::Undo() {
	if (!set) return;
	if (pendingChange) history.Commit(*set);
	pendingChange = false;
	if (auto state = history.Undo(*set)) Restore(*state);
}

void AttackBuilder::Redo() {
	if (!set) return;
	if (pendingChange) history.Commit(*set);
	pendingChange = false;
	if (auto state = history.Redo(*set)) Restore(*state);
}

Attack* AttackBuilder::FindAttack(const UUID& id) {
	const int index = set ? set->Find(id) : -1;
	return index < 0 ? nullptr : &set->attacks[index];
}

Attack& AttackBuilder::AddAttack(const UUID& pose, const std::string& wantedName) {
	const Branch* branch = poses.FindBranch(pose);
	const std::string base = !wantedName.empty() ? wantedName : branch ? branch->name : "Attack";

	Attack attack;
	attack.pose = pose;
	attack.name = base;
	//Scripts start attacks by name, so each keeps its own
	for (int i = 2; set->Find(attack.name) >= 0; ++i) attack.name = base + " " + std::to_string(i);
	set->attacks.push_back(std::move(attack));
	Touch();
	return set->attacks.back();
}

void AttackBuilder::DeleteAttack(const UUID& id) {
	const int index = set->Find(id);
	if (index < 0) return;

	set->attacks.erase(set->attacks.begin() + index);
	auto Unlink = [&id](std::vector<Link>& links) {
		std::erase_if(links, [&id](const Link& link) { return link.target == id; });
	};
	Unlink(set->openers);
	for (Attack& attack : set->attacks) Unlink(attack.links);
	if (selected == id) selected = UUID();
	Touch();
}

void AttackBuilder::MakeVariant(const UUID& id) {
	const Attack* original = FindAttack(id);
	const Card* card = FindCard(id);
	if (!original || !card) return;
	const UUID from = card->parent;
	const Attack source = *original;

	Attack& copy = AddAttack(source.pose, source.name + " variant");
	copy.damage = source.damage;
	copy.hold = source.hold;
	copy.recovery = source.recovery;
	copy.hitStop = source.hitStop;
	selected = copy.id;
	showSelected = true;
	if (!card->reached) return;

	std::vector<Link>& links = set->LinksFrom(from);
	const auto reached = std::find_if(links.begin(), links.end(), [&id](const Link& link) { return link.target == id; });
	if (reached == links.end()) return;

	Link link;
	link.target = copy.id;
	link.press = reached->press;
	for (int v = 0; v < VariantsFrom(from); ++v) {
		link.variant = static_cast<Variant>(v);
		if (DelusiveAttacks::Set::FindLink(links, link.press, link.variant)) continue;
		//Next to the original, so the map shows them one under the other
		links.insert(reached + 1, link);
		return;
	}
}

void AttackBuilder::BeginLink(const UUID& from, const UUID& to, const UUID& pose) {
	newLink = NewLink{ from, to, pose };
	FirstFree(set->LinksFrom(from), newLink.press, newLink.variant, VariantsFrom(from));
	openLinkPopup = true;
}

void AttackBuilder::FinishLink(const UUID& to) {
	Link link;
	link.target = to;
	link.press = newLink.press;
	link.variant = newLink.variant;
	set->LinksFrom(newLink.from).push_back(link);
	selected = to;
	showSelected = true;
	Touch();
}

#pragma endregion

AttackBuilder::Request AttackBuilder::Render(Scene& scene, bool playing, const std::string& open) {
	Request request;
	liveAttack = UUID();
	if (playing) {
		if (auto* player = dynamic_cast<PlayerAgent*>(scene.FetchPlayerRaw())) liveAttack = player->GetAttacks().GetCurrentID();
	}

	if (set) {
		PlaceCards();
		BuildRoute();
	}
	ListPanel(open, playing, request);
	MapPanel(playing);
	//The game shows through where the preview was
	if (!playing) PreviewPanel();
	ImGui::BeginDisabled(playing);
	InspectorPanel(request);
	ImGui::EndDisabled();
	if (set) SettleEdits();
	return request;
}

#pragma region List

void AttackBuilder::ListPanel(const std::string& open, bool playing, Request& request) {
	if (!ImGui::Begin(ListWindow)) {
		ImGui::End();
		return;
	}

	ImGui::SeparatorText("Attack sets");
	if (files.empty()) Hint("None yet - click New at the top. Make one per weapon or enemy");
	for (const std::string& file : files) {
		if (ImGui::Selectable(file.c_str(), file == open)) request.openSet = file;
	}

	if (set) {
		ImGui::BeginDisabled(playing);
		ImGui::SeparatorText("Poses from");
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (DrawBlockPicker("##animationSet", "AnimationSet", set->animationSet)) {
			LinkPoses();
			Touch();
		}
		ImGui::SetItemTooltip("The Animator set this weapon or enemy plays");
		UnusedPoses();
		TestSection();
		ImGui::EndDisabled();
	}
	ImGui::End();
}

void AttackBuilder::UnusedPoses() {
	constexpr float TileSize = 72.0f;
	ImGui::SeparatorText("Poses not used yet");
	bool any = false;
	for (const Branch& branch : poses.branches) {
		//A looping branch is a stance, not an attack
		const bool used = std::any_of(set->attacks.begin(), set->attacks.end(), [&branch](const Attack& a) { return a.pose == branch.id; });
		if (used || branch.loop) continue;
		any = true;

		ImGui::PushID(&branch);
		if (PoseTile(instance.renderer, branch, TileSize, false)) selected = AddAttack(branch.id).id;
		if (ImGui::BeginDragDropSource()) {
			ImGui::SetDragDropPayload("ATTACK_POSE", &branch.id, sizeof(UUID));
			ImGui::TextUnformatted(branch.name.c_str());
			ImGui::EndDragDropSource();
		}
		ImGui::PopID();
		NextTile(TileSize);
	}
	if (any) ImGui::NewLine();
	Hint(any ? "Drag one onto a card to follow up with it, or click to add it on its own" : "Every pose is in the map");
}

void AttackBuilder::TestSection() {
	ImGui::SeparatorText("Test fight");
	const DelusiveParser::DataBlock* enemy = instance.delusiveLibrary.Find(target);
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::BeginCombo("##target", enemy ? BlockLabel(*enemy).c_str() : "Training dummy")) {
		if (ImGui::Selectable("Training dummy", !enemy)) target = UUID();
		for (const DelusiveParser::DataBlock* block : instance.delusiveLibrary.List("Agent")) {
			if (block->type != "EnemyAgent") continue;
			if (std::filesystem::path(instance.delusiveLibrary.GetSourceFile(block->id)).extension() != AGENT_EXT) continue;
			ImGui::PushID(block);
			if (ImGui::Selectable(BlockLabel(*block).c_str(), block->id == target)) target = block->id;
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	ImGui::SetItemTooltip("Who to hit");
	Hint("Test at the top starts it, unsaved edits included. The map lights up the attack being played");
}

#pragma endregion

#pragma region Combo map

AttackBuilder::Card* AttackBuilder::FindCard(const UUID& id) {
	const auto found = std::find_if(cards.begin(), cards.end(), [&id](const Card& card) { return card.id == id; });
	return found == cards.end() ? nullptr : &*found;
}

void AttackBuilder::PlaceCards() {
	cards.assign(1, Card{});
	int lastRow = 0;

	//The first follow-up carries on along the row, every other one branches onto a row of its own.
	//All of them are claimed before going deeper, so an attack sits right after the earliest press to it
	std::vector<UUID> claimed;
	std::function<void(const Card&)> PlaceFollowUps = [&](const Card& from) {
		std::vector<UUID> followUps;
		for (const Link& link : set->LinksFrom(from.id)) {
			if (set->Find(link.target) < 0 || std::find(claimed.begin(), claimed.end(), link.target) != claimed.end()) continue;
			claimed.push_back(link.target);
			followUps.push_back(link.target);
		}
		for (const UUID& id : followUps) {
			const Card card{ id, from.id, from.column + 1, id == followUps.front() ? from.row : ++lastRow, from.reached };
			cards.push_back(card);
			PlaceFollowUps(card);
		}
	};
	PlaceFollowUps(Card{});

	for (const Attack& attack : set->attacks) {
		if (std::find(claimed.begin(), claimed.end(), attack.id) != claimed.end()) continue;
		claimed.push_back(attack.id);
		const Card card{ attack.id, UUID(), 1, ++lastRow, false };
		cards.push_back(card);
		PlaceFollowUps(card);
	}
}

ImVec2 AttackBuilder::MeasureCards(const ImVec2& origin) {
	const float cardHeight = poseSize + ImGui::GetTextLineHeight() * 2.0f + BarHeight + CardPadding * 3.5f;

	//A column is as wide as its widest card, plus room for the labels of the presses leaving it
	std::vector<float> widths, gaps;
	for (Card& card : cards) {
		const Attack* attack = FindAttack(card.id);
		const Branch* branch = attack ? poses.FindBranch(attack->pose) : nullptr;
		const int shown = branch ? std::clamp(static_cast<int>(branch->frames.size()), 1, MaxCardPoses) : 1;
		const float text = ImGui::CalcTextSize(attack ? attack->name.c_str() : "Start").x + PlusSize + CardPadding;
		card.max.x = std::max(poseSize * shown, text) + CardPadding * 2.0f;
		if (card.column >= static_cast<int>(widths.size())) {
			widths.resize(card.column + 1, 0.0f);
			gaps.resize(card.column + 1, 0.0f);
		}
		widths[card.column] = std::max(widths[card.column], card.max.x);
		for (const Link& link : set->LinksFrom(card.id)) {
			gaps[card.column] = std::max(gaps[card.column], ImGui::CalcTextSize(LinkLabel(link).c_str()).x + 48.0f);
		}
	}

	ImVec2 extent(0.0f, 0.0f);
	for (Card& card : cards) {
		float x = 12.0f;
		for (int column = 0; column < card.column; ++column) x += widths[column] + gaps[column];
		const float y = RowGap + card.row * (cardHeight + RowGap);
		extent = ImVec2(std::max(extent.x, x + card.max.x + 12.0f), std::max(extent.y, y + cardHeight + RowGap));
		card.min = ImVec2(origin.x + x, origin.y + y);
		card.max = ImVec2(card.min.x + card.max.x, card.min.y + cardHeight);
	}
	return extent;
}

void AttackBuilder::DrawLinks(const Card& card) {
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const std::vector<Link>& links = set->LinksFrom(card.id);
	for (size_t i = 0; i < links.size(); ++i) {
		const Link& link = links[i];
		const Card* to = FindCard(link.target);
		if (!to) continue;

		//Several presses leading to one attack run side by side
		const int beside = static_cast<int>(std::count_if(links.begin(), links.begin() + i, [&link](const Link& other) { return other.target == link.target; }));
		const float shift = beside * (ImGui::GetTextLineHeight() + 6.0f);

		const float midFrom = (card.min.y + card.max.y) * 0.5f;
		const float midTo = (to->min.y + to->max.y) * 0.5f;
		glm::vec2 a(card.max.x, midFrom + shift), b(to->min.x, midTo + shift);
		glm::vec2 bendA(a.x + (b.x - a.x) * 0.5f, a.y), bendB(a.x + (b.x - a.x) * 0.5f, b.y);
		glm::vec2 arrow(1.0f, 0.0f);
		float labelAt = 0.5f;

		if (to->column <= card.column && to->row == card.row) {
			//Back along the row: round underneath
			a = { card.max.x - 24.0f, card.max.y };
			b = { to->min.x + 24.0f + shift, to->max.y };
			bendA = { a.x, a.y + 44.0f + shift };
			bendB = { b.x, b.y + 44.0f + shift };
			arrow = { 0.0f, -1.0f };
		}
		else if (to->column <= card.column) {
			//Back to another row: between the facing edges
			const bool down = to->row > card.row;
			a = { card.min.x + 30.0f + shift, down ? card.max.y : card.min.y };
			b = { to->max.x - 30.0f + shift, down ? to->min.y : to->max.y };
			arrow = { 0.0f, down ? 1.0f : -1.0f };
			bendA = a + arrow * 30.0f;
			bendB = b - arrow * 30.0f;
		}
		else if (to->row == card.row && to->column > card.column + 1) {
			//Past the cards in between: over the top
			a = { card.max.x - 24.0f, card.min.y };
			b = { to->min.x + 24.0f + shift, to->min.y };
			bendA = { a.x + 20.0f, a.y - 40.0f - shift };
			bendB = { b.x - 20.0f, b.y - 40.0f - shift };
			arrow = { 0.0f, 1.0f };
		}
		else if (to->row != card.row) {
			//Turn off right away and run level, so the label sits on its own row
			bendA = { a.x + 24.0f, a.y };
			bendB = { a.x, b.y };
			labelAt = 0.8f;
		}

		bool onRoute = false;
		for (size_t step = 0; step < route.size(); ++step) onRoute |= RouteLink(step) == &link;
		//Lines away from the combo being looked at step back
		const bool near = onRoute || card.id == selected || link.target == selected;
		const ImVec4 tint = ImGui::ColorConvertU32ToFloat4(PressColours[static_cast<int>(link.press)]);
		const ImU32 colour = ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, near ? 1.0f : 0.5f));
		draw->AddBezierCubic(ImVec2(a.x, a.y), ImVec2(bendA.x, bendA.y), ImVec2(bendB.x, bendB.y), ImVec2(b.x, b.y), colour, onRoute ? 4.0f : 2.0f);

		const glm::vec2 side(arrow.y, arrow.x);
		const glm::vec2 back = b - arrow * 10.0f;
		draw->AddTriangleFilled(ImVec2(b.x, b.y), ImVec2(back.x + side.x * 6.0f, back.y + side.y * 6.0f),
			ImVec2(back.x - side.x * 6.0f, back.y - side.y * 6.0f), colour);

		const float t = labelAt, u = 1.0f - labelAt;
		const glm::vec2 on = a * (u * u * u) + bendA * (3.0f * u * u * t) + bendB * (3.0f * u * t * t) + b * (t * t * t);
		const std::string label = LinkLabel(link);
		const ImVec2 size = ImGui::CalcTextSize(label.c_str());
		const ImVec2 at(on.x - size.x * 0.5f, on.y - size.y * 0.5f);
		draw->AddRectFilled(ImVec2(at.x - 4.0f, at.y - 1.0f), ImVec2(at.x + size.x + 4.0f, at.y + size.y + 1.0f), IM_COL32(20, 21, 27, 235), 4.0f);
		draw->AddText(at, colour, label.c_str());
	}
}

void AttackBuilder::DrawCard(const Card& card, bool playing) {
	//Copied, since the menu below may change the list
	const Attack* found = FindAttack(card.id);
	const Attack attack = found ? *found : Attack{};
	const Branch* branch = found ? poses.FindBranch(attack.pose) : nullptr;
	const ImVec2 size(card.max.x - card.min.x, card.max.y - card.min.y);
	enum class Action { None, Variant, Delete } action = Action::None;

	ImGui::PushID(card.id.ToString().c_str());
	ImGui::SetCursorScreenPos(card.min);
	ImGui::SetNextItemAllowOverlap();
	if (ImGui::InvisibleButton("card", size)) {
		selected = card.id;
		previewTick = 0.0f;
	}
	const bool hovered = ImGui::IsItemHovered();
	const bool live = found && card.id == liveAttack;
	if (live || (showSelected && card.id == selected)) {
		ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleEdgeX | ImGuiScrollFlags_KeepVisibleEdgeY);
		showSelected = false;
	}

	if (!playing && ImGui::BeginDragDropTarget()) {
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ATTACK_LINK")) {
			if (found) BeginLink(*static_cast<const UUID*>(payload->Data), card.id, UUID());
		}
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ATTACK_POSE")) {
			BeginLink(card.id, UUID(), *static_cast<const UUID*>(payload->Data));
		}
		ImGui::EndDragDropTarget();
	}
	if (!playing && ImGui::BeginPopupContextItem("cardMenu")) {
		if (ImGui::MenuItem("Add follow-up...")) BeginLink(card.id, UUID(), UUID());
		if (found && ImGui::MenuItem("Make a variant")) action = Action::Variant;
		ImGui::SetItemTooltip("A copy on the same button, for holding a direction or pausing");
		if (found && ImGui::MenuItem("Delete")) action = Action::Delete;
		ImGui::EndPopup();
	}

	const bool picked = card.id == selected;
	ImDrawList* draw = ImGui::GetWindowDrawList();
	draw->AddRectFilled(card.min, card.max, CardColour, 6.0f);
	draw->PushClipRect(card.min, card.max, true);

	const float line = ImGui::GetTextLineHeight();
	float y = card.min.y + CardPadding;
	draw->AddText(ImVec2(card.min.x + CardPadding, y), card.reached ? TextColour : DimText, found ? attack.name.c_str() : "Start");
	y += line + CardPadding * 0.5f;

	const Branch* shownBranch = found || poses.branches.empty() ? branch : &poses.branches.front();
	const int count = shownBranch ? static_cast<int>(shownBranch->frames.size()) : 0;
	const int shown = std::min(count, MaxCardPoses);
	for (int i = 0; i < shown; ++i) {
		const ImVec2 min(card.min.x + CardPadding + i * poseSize, y);
		DrawThumb(draw, instance.renderer, shownBranch->frames[i], min, ImVec2(min.x + poseSize, min.y + poseSize));
	}
	if (count > shown) {
		const std::string more = "+" + std::to_string(count - shown);
		draw->AddText(ImVec2(card.max.x - CardPadding - ImGui::CalcTextSize(more.c_str()).x, y + poseSize - line), TextColour, more.c_str());
	}
	if (found && count == 0) draw->AddText(ImVec2(card.min.x + CardPadding, y + poseSize * 0.4f), ImGui::GetColorU32(WarningColour), "No pose");
	y += poseSize + CardPadding * 0.5f;

	if (found) {
		char stats[64];
		std::snprintf(stats, sizeof(stats), "%d dmg", attack.damage);
		if (!card.reached) std::snprintf(stats, sizeof(stats), "no way in");
		draw->AddText(ImVec2(card.min.x + CardPadding, y), card.reached ? DimText : ImGui::GetColorU32(WarningColour), stats);

		//Committed part solid, cancellable recovery faint
		const float left = card.min.x + CardPadding, right = card.max.x - CardPadding;
		const float split = left + (right - left) * attack.hold / std::max(attack.Length(), 1);
		const float top = card.max.y - CardPadding - BarHeight;
		draw->AddRectFilled(ImVec2(left, top), ImVec2(split, top + BarHeight), IM_COL32(220, 220, 230, 255));
		draw->AddRectFilled(ImVec2(split, top), ImVec2(right, top + BarHeight), IM_COL32(220, 220, 230, 70));
	}
	draw->PopClipRect();
	draw->AddRect(card.min, card.max, live ? LiveColour : picked ? SelectedColour : hovered ? DimText : CardBorder, 6.0f, 0, live ? 5.0f : picked ? 3.0f : 1.0f);

	if (!playing) {
		const ImVec2 plus(card.max.x - PlusSize - 4.0f, card.min.y + 4.0f);
		ImGui::SetCursorScreenPos(plus);
		if (ImGui::Button("+", ImVec2(PlusSize, PlusSize))) BeginLink(card.id, UUID(), UUID());
		ImGui::SetItemTooltip("Click to add a follow-up, or drag onto another card to lead there");
		if (ImGui::BeginDragDropSource()) {
			ImGui::SetDragDropPayload("ATTACK_LINK", &card.id, sizeof(UUID));
			ImGui::Text("After %s...", found ? attack.name.c_str() : "Start");
			ImGui::EndDragDropSource();
			const ImVec2 mouse = ImGui::GetMousePos();
			draw->AddLine(ImVec2(plus.x + PlusSize, plus.y + PlusSize * 0.5f), mouse, SelectedColour, 2.0f);
		}
	}
	ImGui::PopID();

	if (action == Action::Variant) MakeVariant(card.id);
	else if (action == Action::Delete) DeleteAttack(card.id);
}

void AttackBuilder::LinkPopup() {
	if (openLinkPopup) {
		ImGui::OpenPopup("NewFollowUp");
		openLinkPopup = false;
	}
	if (!ImGui::BeginPopup("NewFollowUp")) return;

	const std::vector<Link>& links = set->LinksFrom(newLink.from);
	const Attack* from = FindAttack(newLink.from);
	ImGui::SeparatorText(from ? ("After " + from->name + ", press").c_str() : "From Start, press");
	for (int p = 0; p < PRESS_COUNT; ++p) {
		if (p > 0) ImGui::SameLine();
		if (ImGui::RadioButton(PressNames[p], static_cast<int>(newLink.press) == p)) newLink.press = static_cast<Press>(p);
	}
	for (int v = 0; v < VariantsFrom(newLink.from); ++v) {
		const Variant variant = static_cast<Variant>(v);
		const Link* taken = DelusiveAttacks::Set::FindLink(links, newLink.press, variant);
		const Attack* goes = taken ? FindAttack(taken->target) : nullptr;
		const std::string label = std::string(VariantNames[v]) + (goes ? "  (goes to " + goes->name + ")" : "");
		ImGui::BeginDisabled(taken != nullptr);
		if (ImGui::RadioButton(label.c_str(), newLink.variant == variant)) newLink.variant = variant;
		ImGui::EndDisabled();
	}

	const bool free = !DelusiveAttacks::Set::FindLink(links, newLink.press, newLink.variant);
	ImGui::BeginDisabled(!free);
	UUID to;
	if (newLink.to.IsValid() || newLink.pose.IsValid()) {
		if (ImGui::Button("Add")) to = newLink.to.IsValid() ? newLink.to : AddAttack(newLink.pose).id;
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
	}
	else {
		ImGui::SeparatorText("New attack from a pose");
		UUID pose;
		if (PoseGrid(instance.renderer, poses, pose)) to = AddAttack(pose).id;
		if (!set->attacks.empty()) {
			ImGui::SeparatorText("Or lead to an attack on the map");
			for (const Attack& attack : set->attacks) {
				ImGui::PushID(&attack);
				if (ImGui::Selectable(attack.name.c_str(), false, ImGuiSelectableFlags_NoAutoClosePopups)) to = attack.id;
				ImGui::PopID();
			}
		}
	}
	ImGui::EndDisabled();

	if (to.IsValid()) {
		FinishLink(to);
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void AttackBuilder::MapPanel(bool playing) {
	if (!ImGui::Begin(MapWindow)) {
		ImGui::End();
		return;
	}
	if (!set) {
		Hint("Open an attack set on the left, or click New at the top");
		ImGui::End();
		return;
	}

	ImGui::SetNextItemWidth(140.0f);
	ImGui::SliderFloat("Pose size", &poseSize, 40.0f, 200.0f, "%.0f");
	ImGui::SameLine();
	ImGui::TextDisabled("+ adds a follow-up, right-click for a variant, middle-drag to pan");

	ImGui::BeginChild("map", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	const ImVec2 extent = MeasureCards(origin);
	//Lines first, so they pass behind the cards
	for (const Card& card : cards) DrawLinks(card);
	//Edits from a card take effect next frame, when the cards are placed again
	const std::vector<Card> drawn = cards;
	for (const Card& card : drawn) {
		if (!card.id.IsValid() || set->Find(card.id) >= 0) DrawCard(card, playing);
	}
	ImGui::SetCursorScreenPos(origin);
	ImGui::Dummy(extent);

	if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) {
		const ImVec2 delta = ImGui::GetIO().MouseDelta;
		ImGui::SetScrollX(ImGui::GetScrollX() - delta.x);
		ImGui::SetScrollY(ImGui::GetScrollY() - delta.y);
	}
	if (!playing && ImGui::IsWindowHovered() && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) DeleteAttack(selected);
	ImGui::EndChild();

	LinkPopup();
	ImGui::End();
}

#pragma endregion

#pragma region Inspector

void AttackBuilder::LinkList(std::vector<Link>& links) {
	const int variants = VariantsFrom(selected);
	int erase = -1;
	for (int i = 0; i < static_cast<int>(links.size()); ++i) {
		Link& link = links[i];
		ImGui::PushID(i);
		const Attack* goes = FindAttack(link.target);
		ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(PressColours[static_cast<int>(link.press)]), "%s", LinkLabel(link).c_str());
		ImGui::SameLine();
		ImGui::Text("-> %s", goes ? goes->name.c_str() : "nothing");

		const float width = (ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x * 2.0f) * 0.5f;
		int press = static_cast<int>(link.press);
		ImGui::SetNextItemWidth(width * 0.8f);
		if (ImGui::Combo("##press", &press, PressNames, PRESS_COUNT)) {
			link.press = static_cast<Press>(press);
			Touch();
		}
		ImGui::SameLine();
		int variant = static_cast<int>(link.variant);
		ImGui::SetNextItemWidth(width * 1.2f);
		if (ImGui::Combo("##variant", &variant, VariantNames, variants)) {
			link.variant = static_cast<Variant>(variant);
			Touch();
		}
		ImGui::SameLine();
		if (ImGui::Button("x")) erase = i;
		ImGui::SetItemTooltip("Remove this follow-up; the attack it leads to stays");

		if (DelusiveAttacks::Set::FindLink(links, link.press, link.variant) != &link) Warning("Same press as one above, so it never happens");
		ImGui::PopID();
	}
	if (erase >= 0) {
		links.erase(links.begin() + erase);
		Touch();
	}
	if (links.empty()) Hint("Nothing yet");
	if (ImGui::Button("Add follow-up...")) BeginLink(selected, UUID(), UUID());
}

void AttackBuilder::PoseWarnings(const Attack& attack, const Branch& branch) {
	int lastStart = 0;
	bool hits = false;
	for (const Frame& frame : branch.frames) {
		if (&frame != &branch.frames.back()) lastStart += frame.ticks;
		for (const DelusiveAnimation::Box& box : frame.boxes) hits |= box.type == DelusiveAnimation::BoxType::Hit;
	}
	if (!hits) Warning("No hitbox on this pose, so it never hits. Add one in the Animator");
	if (lastStart >= attack.Length()) Warning("The attack ends before its last drawing shows");
}

void AttackBuilder::InspectorPanel(Request& request) {
	if (!ImGui::Begin(InspectorWindow)) {
		ImGui::End();
		return;
	}
	if (!set) {
		ImGui::End();
		return;
	}

	Attack* attack = FindAttack(selected);
	if (!attack) {
		ImGui::SeparatorText("Start");
		Hint("What each press does when not already attacking");
		LinkList(set->openers);
		ImGui::End();
		return;
	}

	char name[128];
	std::snprintf(name, sizeof(name), "%s", attack->name.c_str());
	if (ImGui::InputText("Name", name, sizeof(name))) {
		attack->name = name;
		Touch();
	}
	ImGui::SetItemTooltip("Enemy scripts start the attack by this name");

	const Branch* branch = poses.FindBranch(attack->pose);
	if (ImGui::Button(branch ? ("Pose: " + branch->name).c_str() : "Pick a pose...")) ImGui::OpenPopup("PickPose");
	ImGui::SetItemTooltip("Swap the drawings; damage, timing and follow-ups stay");
	if (ImGui::BeginPopup("PickPose")) {
		if (PoseGrid(instance.renderer, poses, attack->pose)) {
			Touch();
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	if (branch) {
		ImGui::SameLine();
		if (ImGui::Button("Edit")) request.editPose = attack->pose;
		ImGui::SetItemTooltip("Open this pose in the Animator: drawings and hitboxes");
		PoseWarnings(*attack, *branch);
	}

	ImGui::SeparatorText("Hit");
	if (ImGui::DragInt("Damage", &attack->damage, 0.05f, 0, 999, "%d", ImGuiSliderFlags_AlwaysClamp)) Touch();
	if (TickField("Hit stop", attack->hitStop, 0, "How long the world freezes when it lands")) Touch();

	ImGui::SeparatorText("Timing");
	if (TickField("Hold", attack->hold, 1, "Committed: nothing cancels it. The next press comes out when this ends")) Touch();
	if (TickField("Recovery", attack->recovery, 0, "Follow-ups, dodges and weapon swaps cancel this part")) Touch();

	ImGui::SeparatorText("Leads to");
	LinkList(attack->links);

	ImGui::Separator();
	if (ImGui::Button("Delete attack")) DeleteAttack(selected);
	ImGui::End();
}

#pragma endregion

#pragma region Preview

void AttackBuilder::BuildRoute() {
	route.clear();
	for (const Card* card = FindCard(selected); card && card->id.IsValid(); card = card->parent.IsValid() ? FindCard(card->parent) : nullptr) {
		route.insert(route.begin(), card->id);
	}

	//Then on along the first follow-ups, until one repeats
	UUID last = selected;
	for (bool more = true; more;) {
		more = false;
		for (const Link& link : set->LinksFrom(last)) {
			if (set->Find(link.target) < 0 || std::find(route.begin(), route.end(), link.target) != route.end()) continue;
			last = link.target;
			route.push_back(last);
			more = true;
			break;
		}
	}
}

const Link* AttackBuilder::RouteLink(size_t step) const {
	const std::vector<Link>& links = set->LinksFrom(step == 0 ? UUID() : route[step - 1]);
	const auto found = std::find_if(links.begin(), links.end(), [&](const Link& link) { return link.target == route[step]; });
	return found == links.end() ? nullptr : &*found;
}

int AttackBuilder::StepTicks(size_t step) const {
	const Attack& attack = set->attacks[set->Find(route[step])];
	if (step + 1 == route.size()) return std::max(attack.Length(), 1);
	const Link* next = RouteLink(step + 1);
	return std::max(next && next->variant == Variant::Pause ? attack.PauseStart() : attack.hold, 1);
}

void AttackBuilder::DrawStage(const Frame& frame, const ImVec2& min, const ImVec2& max) const {
	if (frame.texturePath.empty()) return;
	const unsigned int texture = instance.renderer.GetTexture(frame.texturePath);
	const glm::ivec2 size = instance.renderer.GetTextureSize(frame.texturePath);
	if (!texture || size.y <= 0) return;

	//One scale for the whole set, so poses don't change size as they play
	float tallest = 1.0f;
	for (const Branch& branch : poses.branches) {
		for (const Frame& other : branch.frames) {
			if (other.texturePath.empty()) continue;
			instance.renderer.GetTexture(other.texturePath);
			tallest = std::max(tallest, static_cast<float>(instance.renderer.GetTextureSize(other.texturePath).y));
		}
	}
	const float scale = (max.y - min.y) / tallest;
	const glm::vec2 pivot = poses.PivotFor(frame, size);
	const glm::vec2 origin((min.x + max.x) * 0.5f, min.y + poses.defaultPivot.y * tallest * scale);
	auto At = [&](const glm::vec2& pixel) {
		const glm::vec2 at = origin + (pixel - pivot) * scale;
		return ImVec2(at.x, at.y);
	};

	ImDrawList* draw = ImGui::GetWindowDrawList();
	draw->AddRectFilled(min, max, PoseBackdrop);
	draw->AddImage(ImTextureRef(static_cast<ImTextureID>(texture)), At(glm::vec2(0.0f)), At(glm::vec2(size)), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
	if (!showBoxes) return;
	for (const DelusiveAnimation::Box& box : frame.boxes) {
		draw->AddRect(At(box.position), At(box.position + box.size), box.type == DelusiveAnimation::BoxType::Hit ? HitColour : HurtColour, 0.0f, 0, 2.0f);
	}
}

void AttackBuilder::PreviewPanel() {
	if (!ImGui::Begin(PreviewWindow)) {
		ImGui::End();
		return;
	}
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const ImVec2 corner = ImGui::GetWindowPos(), area = ImGui::GetWindowSize();
	viewCentre = { (corner.x - viewport->Pos.x + area.x * 0.5f) / viewport->Size.x * 2.0f - 1.0f,
		1.0f - (corner.y - viewport->Pos.y + area.y * 0.5f) / viewport->Size.y * 2.0f };
	if (!set || route.empty()) {
		Hint(set ? "Press + on Start to add the first attack" : "The combo plays here");
		ImGui::End();
		return;
	}

	int total = 0, damage = 0;
	for (size_t step = 0; step < route.size(); ++step) {
		total += StepTicks(step);
		damage += set->attacks[set->Find(route[step])].damage;
	}

	if (ImGui::Button(previewing ? "Pause" : "Play")) previewing = !previewing;
	ImGui::SameLine();
	ImGui::Checkbox("Boxes", &showBoxes);
	ImGui::SameLine();
	ImGui::TextDisabled("%d hits, %d damage in %.2f s", static_cast<int>(route.size()), damage, Seconds(total));

	//A short rest between loops, so the start of the combo reads
	constexpr float LoopRest = 20.0f;
	if (previewing) previewTick += ImGui::GetIO().DeltaTime * DELUSIVE_TICKS_PER_SECOND;
	if (previewTick >= total + LoopRest) previewTick = 0.0f;
	const int tick = std::min(static_cast<int>(previewTick), total - 1);

	const float labelHeight = ImGui::GetTextLineHeight() + 4.0f;
	const float stripHeight = std::clamp(ImGui::GetContentRegionAvail().y * 0.35f, 60.0f, 130.0f);
	const ImVec2 stage = ImGui::GetCursorScreenPos();
	const ImVec2 space = ImGui::GetContentRegionAvail();
	const float stripTop = stage.y + space.y - stripHeight;
	const float tickWidth = space.x / total;
	ImDrawList* draw = ImGui::GetWindowDrawList();

	//Every drawing of the combo, as wide as it is on screen, under the press that leads to it
	int start = 0;
	for (size_t step = 0; step < route.size(); ++step) {
		const Attack& attack = set->attacks[set->Find(route[step])];
		const Branch* branch = poses.FindBranch(attack.pose);
		const int ticks = StepTicks(step);
		const ImVec2 min(stage.x + start * tickWidth, stripTop);
		const ImVec2 max(min.x + ticks * tickWidth - 3.0f, stripTop + stripHeight);
		const bool current = tick >= start && tick < start + ticks;
		if (current) {
			if (const Frame* frame = FrameAt(branch, tick - start)) DrawStage(*frame, stage, ImVec2(stage.x + space.x, stripTop - 6.0f));
		}

		ImGui::SetCursorScreenPos(min);
		ImGui::PushID(static_cast<int>(step));
		if (ImGui::InvisibleButton("step", ImVec2(std::max(max.x - min.x, 1.0f), stripHeight))) {
			selected = route[step];
			previewTick = static_cast<float>(start);
		}
		ImGui::SetItemTooltip("%s: %d ticks here", attack.name.c_str(), ticks);
		ImGui::PopID();

		draw->AddRectFilled(min, max, CardColour, 4.0f);
		draw->PushClipRect(min, max, true);
		int frameStart = 0;
		for (size_t i = 0; branch && i < branch->frames.size() && frameStart < ticks; ++i) {
			//The last drawing holds until the attack is over
			const Frame& frame = branch->frames[i];
			const int end = i + 1 == branch->frames.size() ? ticks : std::min(frameStart + frame.ticks, ticks);
			DrawThumb(draw, instance.renderer, frame, ImVec2(min.x + frameStart * tickWidth, min.y + labelHeight),
				ImVec2(min.x + end * tickWidth - 3.0f, max.y - 2.0f));
			frameStart = end;
		}
		const Link* link = RouteLink(step);
		const ImU32 colour = link ? PressColours[static_cast<int>(link->press)] : DimText;
		draw->AddText(ImVec2(min.x + 4.0f, min.y + 1.0f), colour, link ? LinkLabel(*link).c_str() : attack.name.c_str());
		draw->PopClipRect();
		draw->AddRect(min, max, route[step] == selected ? SelectedColour : CardBorder, 4.0f, 0, current ? 2.0f : 1.0f);
		start += ticks;
	}

	const float playhead = stage.x + std::min(previewTick, static_cast<float>(total)) * tickWidth;
	draw->AddLine(ImVec2(playhead, stripTop - 2.0f), ImVec2(playhead, stripTop + stripHeight), SelectedColour, 2.0f);
	ImGui::End();
}

#pragma endregion

#pragma region Test fight

std::unique_ptr<Agent> AttackBuilder::CreatePlayer(Scene& scene) const {
	//The real player, when a scene or agent file already has one moving with these poses
	const DelusiveLibrary& library = instance.delusiveLibrary;
	for (const UUID& animator : library.FindReferences(set->animationSet)) {
		for (const UUID& owner : library.FindReferences(animator)) {
			const DelusiveParser::DataBlock* block = library.Find(owner);
			if (!block || block->type != "PlayerAgent") continue;
			if (auto player = Agent::FromRecipe(*block, instance, &scene)) return player;
		}
	}

	auto player = std::make_unique<PlayerAgent>(instance);
	player->SetID(UUID::GenerateRandom());
	player->LinkScene(&scene);
	player->AddComponent<SpriteComponent>();
	player->AddComponent<HurtboxCollider>();
	player->AddComponent<AnimatorComponent>()->LinkSet(set->animationSet);
	return player;
}

std::unique_ptr<Agent> AttackBuilder::CreateTarget(Scene& scene) const {
	if (const DelusiveParser::DataBlock* block = instance.delusiveLibrary.Find(target)) {
		if (auto enemy = Agent::FromRecipe(*block, instance, &scene)) return enemy;
	}

	auto dummy = std::make_unique<EnemyAgent>(instance);
	dummy->SetID(UUID::GenerateRandom());
	dummy->SetName("Training dummy");
	dummy->SetMaxHealth(DummyHealth);
	dummy->AddComponent<SpriteComponent>()->SetTexturePath(DEFAULT_SPRITE);
	dummy->AddComponent<HurtboxCollider>();
	return dummy;
}

void AttackBuilder::StartTest(GameManager& game) {
	if (!set) return;
	game.Play();
	Scene& scene = game.GetActiveScene();
	scene.Clear();

	std::unique_ptr<Agent> player = CreatePlayer(scene);
	if (auto* attacker = dynamic_cast<PlayerAgent*>(player.get())) attacker->GetAttacks().SetAttacks(*set);
	player->SetPosition(glm::vec2(0.0f));

	std::unique_ptr<Agent> enemy = CreateTarget(scene);
	enemy->SetPosition({ DummyDistance, 0.0f });

	auto camera = std::make_unique<CameraAgent>(instance);
	camera->SetID(UUID::GenerateRandom());
	camera->SetZoom(TestZoom);
	camera->SetScreenOffset(viewCentre);

	scene.AddAgent(std::move(player));
	scene.AddAgent(std::move(enemy));
	scene.AddAgent(std::move(camera));
}

#pragma endregion
