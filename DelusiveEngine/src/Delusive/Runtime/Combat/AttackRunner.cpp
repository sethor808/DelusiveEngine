#include <Delusive/Runtime/Combat/AttackRunner.h>
#include <Delusive/Runtime/Agents/Agent.h>
#include <Delusive/Runtime/Collision/HitData.h>
#include <Delusive/Runtime/Components/AnimatorComponent.h>
#include <Delusive/Runtime/Core/DelusiveLibrary.h>
#include <Delusive/Runtime/Core/DelusiveRegistry.h>
#include <Delusive/Runtime/Core/TickState.h>
#include <Delusive/Runtime/Utils/DelusiveMacros.h>
#include <Delusive/Runtime/Utils/PropertyDraw.h>
#include <imgui/imgui.h>
#include <iostream>

using DelusiveAttacks::Link;
using DelusiveAttacks::Press;
using DelusiveAttacks::Set;
using DelusiveAttacks::Variant;

namespace {
	constexpr int BUFFER_TICKS = 12;
	constexpr float STICK_THRESHOLD = 0.5f;
}

AttackRunner::AttackRunner(Agent& owner, DelusiveInstance& instance)
	: owner(owner), instance(instance) {
}

void AttackRunner::RegisterProperties(PropertyRegistry& registry) {
	registry.Register("attackSet", &setID);
	registry.Hide("attackSet");
}

void AttackRunner::DrawImGui() {
	if (DrawBlockPicker("Attack set", "AttackSet", setID, "<from animation set>")) linked = false;
	ImGui::SetItemTooltip("Made in the Attacks tab. Left alone, the first set made for this agent's animation set is used");
}

AnimatorComponent* AttackRunner::FetchAnimator() const {
	return owner.GetComponent<AnimatorComponent>();
}

void AttackRunner::SetAttacks(const Set& _set) {
	set = _set;
	linked = true;
	current = -1;
}

void AttackRunner::EnsureLinked() {
	if (linked) return;
	linked = true;

	UUID wanted = setID;
	AnimatorComponent* animator = FetchAnimator();
	if (!wanted.IsValid() && animator && animator->GetSetID().IsValid()) {
		const std::string animationSet = animator->GetSetID().ToString();
		for (const DelusiveParser::DataBlock* block : instance.delusiveLibrary.List("AttackSet")) {
			const auto made = block->properties.find("animationSet");
			if (made == block->properties.end() || made->second != animationSet) continue;
			wanted = block->id;
			break;
		}
	}

	if (!wanted.IsValid()) std::cerr << "[AttackRunner] No attack set for " << owner.GetName() << std::endl;
	else set.FromLibrary(instance.delusiveLibrary, wanted);
}

void AttackRunner::Buffer(Press press) {
	buffered = press;
	bufferTicks = BUFFER_TICKS;
	pausedPress = current >= 0 && timer >= set.attacks[current].PauseStart();
}

void AttackRunner::Update(float stickX, bool canStart) {
	if (bufferTicks > 0) --bufferTicks;

	if (current < 0) {
		if (!canStart || bufferTicks <= 0) return;
		EnsureLinked();
		Follow(set.openers, stickX);
		return;
	}

	++timer;
	if (!IsRecovering()) return;
	if (bufferTicks > 0 && Follow(set.attacks[current].links, stickX)) return;
	if (timer >= set.attacks[current].Length()) End();
}

bool AttackRunner::Follow(const std::vector<Link>& links, float stickX) {
	const float ahead = owner.GetTransform().scale.x < 0.0f ? -stickX : stickX;

	const Link* link = pausedPress ? Set::FindLink(links, buffered, Variant::Pause) : nullptr;
	if (!link && ahead > STICK_THRESHOLD) link = Set::FindLink(links, buffered, Variant::Forward);
	if (!link && ahead < -STICK_THRESHOLD) link = Set::FindLink(links, buffered, Variant::Back);
	if (!link) link = Set::FindLink(links, buffered, Variant::Normal);

	const int next = link ? set.Find(link->target) : -1;
	if (next < 0) return false;
	Play(next);
	return true;
}

bool AttackRunner::Start(const std::string& attackName) {
	EnsureLinked();
	const int index = set.Find(attackName);
	if (index < 0) return false;
	Play(index);
	return true;
}

void AttackRunner::Play(int index) {
	AnimatorComponent* animator = FetchAnimator();
	if (animator && current < 0) idleBranch = animator->GetBranchName();

	current = index;
	timer = 0;
	bufferTicks = 0;
	pausedPress = false;

	//The branch's frames carry the hitboxes, so the hit comes out with the first one
	const DelusiveAttacks::Attack& attack = set.attacks[index];
	if (animator && !animator->PlayBranch(attack.pose)) {
		std::cerr << "[AttackRunner] The animation set has no pose for " << attack.name << std::endl;
	}
}

void AttackRunner::End() {
	if (current < 0) return;
	current = -1;

	AnimatorComponent* animator = FetchAnimator();
	if (animator && !idleBranch.empty()) animator->PlayBranch(idleBranch);
}

bool AttackRunner::IsRecovering() const {
	return current >= 0 && timer >= set.attacks[current].hold;
}

UUID AttackRunner::GetCurrentID() const {
	return current >= 0 ? set.attacks[current].id : UUID();
}

void AttackRunner::ModifyHit(HitData& hit) const {
	if (current < 0) return;
	hit.damage = set.attacks[current].damage;
	hit.hitStop = set.attacks[current].hitStop * DELUSIVE_TICK_SECONDS;
}

void AttackRunner::SyncTick(TickState& state) {
	state.Sync(current);
	state.Sync(timer);
	state.Sync(buffered);
	state.Sync(bufferTicks);
	state.Sync(pausedPress);
	state.Sync(idleBranch);
}
