# Attack builder

The **Attacks** tab maps what each press does. Make one attack set per weapon or enemy; sets are saved in `assets/attacks/`.

## Making a combo

1. In the **Animator**, give each attack its own branch: its drawings and hitboxes.
2. In **Attacks**, click **New** and pick the animation set under *Poses from*.
3. Press **+** on *Start*, choose Light or Heavy, and click a pose. That adds the first attack.
4. Press **+** on that card for what comes next, and so on. Drag a **+** onto another card to lead to an attack already on the map, including back to an earlier one.
5. Right-click a card and **Make a variant** for a second attack on the same button. The one that fits best wins:

| Variant | When |
|---|---|
| After a pause | pressed in the later half of the recovery |
| Holding forward / back | stick held toward or away from where the character faces |
| Plain | everything else |

Selecting a card plays the whole combo through it in the Preview. **Test** fights a dummy or an enemy with unsaved edits, and the map lights up the attack being played.

## Timing

- **Hold**: committed. Nothing cancels it, and the next press comes out when it ends.
- **Recovery**: follow-ups, dodges and weapon swaps cancel it.
- **Hit stop**: how long the world freezes when the attack lands.

The bar on a card shows hold (solid) against recovery (faint). Times are ticks, 60 a second.

## Who uses a set

Players and enemies have an *Attack set* field in the Inspector. Left alone, they use the first set made for their animation set. Enemy scripts start attacks by name, see [EnemyScripting.md](EnemyScripting.md).
