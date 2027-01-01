# Enemy scripting

## Making an enemy

1. Open the **Enemies** tab and click **New**. The enemy starts with a sprite, a hurtbox, a Pathfinding component and an empty Behaviour (script) slot, on team 2 so enemies don't hit each other.
2. Set its stats in the Inspector: `maxHealth`, `moveSpeed`, `description` (the compendium text).
3. Pick a script in the Behaviour component. Add an Animator component when it has poses.
4. Press **Test** at the top. The enemy fights the player in an empty arena, or in a scene picked under *Test fight*, with unsaved edits included. Each enemy shows its script state and HP above it while the test runs. F5 pauses, F4/F6 step, F7/F8 slow down.

## Writing a script

**New script...** in the Enemies panel writes `<Name>.h` and `<Name>.cpp` into `DelusiveScripts/.../EnemyLogic`. Rebuild and it shows up in the Behaviour component's list. Every header in `EnemyLogic` whose class has the file's name and a `GetType` is registered by the build, so nothing else needs editing.

A script derives `EnemyScript`, calls `EnemyScript::Update(deltaTime)` first, then switches on its state:

```cpp
switch (GetState()) {
case Chase:
	MoveTo(TargetPosition());
	if (DistanceToTarget() < attackRange) SetState(Windup);
	break;
case Windup:
	if (StateStarted()) {
		Stop();
		Pose("Windup");
	}
	if (InStateFor(windupTime)) SetState(Attack);
	break;
}
```

Moves mix freely: switch which one you call as the state changes, e.g. `Orbit` while waiting for an opening, `Lunge` on the attack, `KeepDistance` for a ranged enemy. They all work out their own circle maths, walls and pathing.

Register tuning fields in `RegisterProperties` so they show in the Inspector, and add a `SyncTick` line for each field that play changes, or rewind won't restore it. Return names from `StateName` for the live labels.

## EnemyScript helpers

| Group | Calls |
|---|---|
| Target | `Target()` (the set target, otherwise the player), `HasTarget()`, `Position()`, `TargetPosition()`, `DistanceToTarget()`, `DirectionToTarget()` |
| Movement | `MoveTo(goal)`, `MoveTo(goal, speed)`, `MoveAway(threat, distance)`, `Stop()`, `HasArrived()`, `GetMoveDirection()`, `GetSpeed()` (the enemy's moveSpeed). Paths around walls when the enemy has a Pathfinding component, else straight lines. Call MoveTo every tick with where it should be |
| Sight | `CanSeeTarget()` (no wall in between), `InRange(min, max)`, `GetTargetVelocity()`, `PredictTargetPosition(seconds)` (lead shots, cut-offs) |
| Moves (call every tick) | `Chase(stopDistance)`, `KeepDistance(min, max)`, `Orbit(radius)` (turns back at walls; `ReverseOrbit()`), `ArcTo(goal, bend)` (curved approach, bend -1 to 1 picks side and width), `Flank(radius)` (comes round behind where the target is heading), `Wander(radius)` (around its start, half speed) |
| Bursts | `Dash(direction, distance, seconds)`, `Lunge(distance, seconds)` (at the target), `IsDashing()`. Fast start easing out, ends early at a wall, other movement waits for it, `Stop()` cancels |
| States | `SetState(s)`, `GetState()`, `StateStarted()` (first tick in a state), `InStateFor(seconds)`, `GetStateTime()` |
| Animation | `Pose(branch)`, `Trigger(flag)`, `SetFlag(flag, value)` - hitboxes come from the animation's frames |
| Attacks | `StartAttack(name)` plays an attack from the enemy's attack set: pose, hitboxes, damage and timing. `FollowUp(press)` carries on along the chain, `IsAttacking()`, `StopAttack()`. Make the set in the **Attacks** tab, see [AttackBuilder.md](AttackBuilder.md) |
| Combat | `HitAround(radius, damage)`, `Spawn(agentFile, position)` (aimed at the target), `Die()` |
| Hooks | override `OnHit(const HitData&)` and `OnDeath()` |
