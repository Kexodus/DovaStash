#pragma once

// Silent moves (DESIGN §8.2): what Dova Stash moves makes no sound and no "added/removed" HUD line. The engine's
// RemoveItem / AddObjectToContainer (what Dova Stash calls) show no inventory line; the sounds and lines come
// from what reacts to a move: the item's pick-up / put-down sound and an actor's equip / unequip sound go
// through Actor::PlayPickUpSound, and a script's non-silent RemoveItem / AddItem on the player ("Iron Sword
// removed") through SendHUDMessage::ShowHUDMessage plus the player's PlayPickUpSound.
//
//   PlayerCharacter::PlayPickUpSound, Character::PlayPickUpSound (vtable slot 0xA3, VR 0xA4; CommonLib write_vfunc)
//       Muted for the player while Dova Stash is moving items (ItemMover::Moving: its batches, display transfers,
//       sell chest, mannequin stash), and for an actor and object Expect named in the last seconds (a mannequin's
//       script equipping the armor put in it, a plaque's script taking the item from the player).
//   SendHUDMessage::ShowHUDMessage (SE 52050 / AE 52933, MinHook detour; not on VR)
//       Drops the player's "<item> added/removed" line (sAddItemtoInventory / sRemoveItemfromInventory) for an
//       item Dova Stash is moving or Expect named. Every other line (Dova Stash's own summary included) passes.
//
// Moves the player makes in a menu are never touched: nothing is muted outside those windows and objects.

namespace dova::hooks::quiet
{
	// Installs the hooks (once). Main thread, kDataLoaded. Never throws.
	void Install();

	// A display's script answers a Dova Stash move of `a_object` within the next seconds (a mannequin equips it, a
	// plaque takes it from the player, a case sends it back): `a_actor`'s sounds for that object (any object when
	// null) and, for the player, its "added/removed" line are muted for that while. Any thread.
	void Expect(const RE::TESObjectREFR* a_actor, const RE::TESBoundObject* a_object);
}
