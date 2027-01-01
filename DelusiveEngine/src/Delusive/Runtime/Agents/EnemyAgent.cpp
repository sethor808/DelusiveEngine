#include <Delusive/Runtime/Agents/EnemyAgent.h>
#include <Delusive/Runtime/Components/DelusiveComponents.h>
#include <Delusive/Runtime/Collision/HitData.h>
#include <Delusive/Runtime/Core/TickState.h>

EnemyAgent::EnemyAgent(DelusiveInstance& instance)
    : Agent(instance), attacks(*this, instance)
{
    SetName("New EnemyAgent");
    SetScale({ 1.0f, 1.0f });
    velocity = { 0.0f, 0.0f };

    RegisterProperties();
}

void EnemyAgent::RegisterProperties() {
    Agent::RegisterProperties();

    registry->Register("moveSpeed", &moveSpeed);
    registry->Register("damping", &damping);
    registry->Register("maxHealth", &maxHealth);
    registry->Register("description", &description);
	attacks.RegisterProperties(*registry);
}

void EnemyAgent::DrawPropertiesImGui() {
	Agent::DrawPropertiesImGui();
	attacks.DrawImGui();
}

std::string EnemyAgent::GetType() const{
    return "EnemyAgent";
}

void EnemyAgent::Update(float deltaTime) {
    //if (logicScript) {
      //  logicScript->Update(deltaTime);
    //}

	//Scripts pick variants by attack name, so there is no stick to read
	attacks.Update(0.0f, false);

    for (auto& comp : GetComponents()) {
        comp->Update(deltaTime);
    }
}

void EnemyAgent::Draw(const glm::mat4& projection) const {
    for (const auto& comp : this->GetComponents()) {
        comp->Draw(projection);
    }
}

void EnemyAgent::DrawImGui() {
    Agent::DrawImGui();
    /*
    int currentIndex = 0;
    for (int i = 0; i < (int)names.size(); i++) {
        if (names[i] == scriptName) { currentIndex = i; break; }
    }

    if (ImGui::Combo("Script", &currentIndex,
        [](void* data, int idx, const char** out_text) {
            auto& vec = *reinterpret_cast<std::vector<std::string>*>(data);
            if (idx < 0 || idx >= (int)vec.size()) return false;
            *out_text = vec[idx].c_str();
            return true;
        },
        (void*)&names, (int)names.size())) {
        SetScript(names[currentIndex]);
    }
    */
}

void EnemyAgent::SetTarget(Agent* target) {
    this->target = target;
}

void EnemyAgent::ModifyOutgoingHit(HitData& hit) const {
	attacks.ModifyHit(hit);
}

bool EnemyAgent::HitEvent(const HitData& hit) {
	if (IsDestroyed()) return false;

	damageTaken += hit.damage;
	const bool killed = GetHealth() <= 0;
	for (ScriptComponent* component : GetComponentsOfType<ScriptComponent>()) {
		BehaviourScript* script = component->GetScript();
		if (!script) continue;
		script->OnHit(hit);
		if (killed) script->OnDeath();
	}

	if (killed) Destroy();
	return true;
}

void EnemyAgent::SyncTick(TickState& state) {
	Agent::SyncTick(state);
	state.Sync(target);
	state.Sync(damageTaken);
	attacks.SyncTick(state);
	state.Sync(velocity);
	state.Sync(acceleration);
	state.Sync(impulse);
}
