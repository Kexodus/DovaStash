#include "UI/Overlay.h"

#include "Events/EventSinks.h"
#include "Game/Displays.h"
#include "Game/FormUtil.h"
#include "Home/HomeRegistry.h"
#include "Icons/IconService.h"
#include "Settings.h"
#include "UI/Prisma/PrismaHost.h"

namespace dova::ui::overlay
{
	namespace
	{
		constexpr auto        kRootName = "DovaStashOverlay";
		constexpr float       kRescanSeconds = 0.25f;  // which containers are shown
		constexpr float       kIconTTLSeconds = 3.0f;  // how long a container's icon row is cached
		constexpr std::size_t kMaxIcons = 5;           // per container, like QuickLoot's row; then "+N"
		constexpr float       kSightSlack = 48.0f;     // a sight ray stopped this close to the icon reached it (its own shelf)

		struct CachedRow
		{
			icons::IconRow row;
			float          age{ 0.0f };
		};

		struct Target
		{
			RE::FormID     formID{ 0 };  // the container
			RE::FormID     anchor{ 0 };  // where the icons go: the container, or the activator that opens it
			icons::IconRow row;
			float          distance{ 0.0f };
			bool           marked{ false };  // a marked display: full size, no range, sight or icon limit
		};

		// A display the player marked (SetMarked): its icon and where it goes, fixed when it was marked.
		struct Mark
		{
			core::IconRef icon;
			core::FormRef anchor;  // the display, a rack's trigger (a full rack's activator is disabled), or a case slot's lid
		};
		std::mutex                       g_marksLock;
		std::map<core::FormRef, Mark>    g_marks;

		std::vector<std::pair<core::FormRef, Mark>> Marks()
		{
			std::scoped_lock lock(g_marksLock);
			return { g_marks.begin(), g_marks.end() };
		}

		// One loaded icon inside a container's row.
		struct IconState
		{
			core::IconRef applied;     // what the clip currently shows
			bool          loading{ false };
			int           loadFrames{ 0 };  // frames spent waiting for loadMovie
			bool          labelSet{ false };
			double        baseWidth{ 0.0 };
			double        baseHeight{ 0.0 };
		};

		// One HUD clip per shown container ("s0".."sN" under kRootName), reused across frames. Inside it:
		// "i0".."i4" (one icon each), "b0".."b4" (an icon's badge, IconRef::HasBadge) and "more" (the "+N" text).
		struct Slot
		{
			RE::FormID             formID{ 0 };
			std::vector<IconState> icons;
			std::vector<IconState> badges;
		};

		struct State
		{
			std::vector<Target>                       targets;
			std::vector<Slot>                         slots;
			std::unordered_map<RE::FormID, CachedRow> rowCache;
			std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> lastSeen;  // line-of-sight hysteresis
			float                                     sinceRescan{ kRescanSeconds };
			bool                                      visible{ false };
			RE::FormID                                frameCell{ 0 };  // the player's cell at the last frame (hang bisect)
		};
		State g_state;

		bool OverlayAllowed()
		{
			auto* player = game::Player();
			if (!player || !player->GetParentCell() || player->IsInCombat()) {
				return false;
			}
			auto* ui = RE::UI::GetSingleton();
			if (!ui || ui->GameIsPaused()) {
				return false;
			}
			for (const auto& menu : ui->menuStack) {
				if (menu && menu->menuFlags.any(RE::IMenu::Flag::kPausesGame, RE::IMenu::Flag::kUsesCursor, RE::IMenu::Flag::kModal)) {
					return false;
				}
			}
			if (dova::ui::prisma::Host::Get().IsOpen()) {
				return false;  // Dova Stash's page, also unpaused ([UI] bPauseGame off): no icons over it
			}
			return !ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) && !ui->IsMenuOpen(RE::Console::MENU_NAME);
		}

		std::string Describe(const icons::IconRow& a_row)
		{
			std::string out;
			for (const auto& icon : a_row.icons) {
				out += (out.empty() ? "" : ",") + icon.label;
			}
			if (a_row.extra) {
				out += std::format(",+{}", a_row.extra);
			}
			return out;
		}

		std::optional<RE::NiPoint3> IconPoint(RE::TESObjectREFR* a_ref);

		// Whether the camera sees the point the icon floats at. The engine's HasLineOfSight failed on the
		// activators in front of hidden chests (a potion shelf's: trigger or no collision), so the icon of a
		// container opened through one never showed. One line-of-sight ray to the icon instead: it counts as
		// seen when nothing stops it, or what stops it is the anchor, the container, the player, or within
		// kSightSlack of the icon (the shelf the anchor stands on).
		bool InSight(RE::TESObjectREFR* a_anchor, RE::TESObjectREFR* a_container)
		{
			auto*      camera = RE::Main::WorldRootCamera();
			auto*      cell = a_anchor->GetParentCell();
			auto*      world = cell ? cell->GetbhkWorld() : nullptr;
			const auto to = IconPoint(a_anchor);
			if (!camera || !world || !to) {
				return true;  // nothing to test against: don't hide it
			}
			const auto  from = camera->world.translate;
			const float length = from.GetDistance(*to);
			if (length <= kSightSlack) {
				return true;
			}
			const float     scale = RE::bhkWorld::GetWorldScale();
			RE::bhkPickData pick;
			pick.rayInput.from = RE::hkVector4(from * scale);
			pick.rayInput.to = RE::hkVector4(*to * scale);
			pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
			{
				RE::BSReadLockGuard lock(world->worldLock);
				world->PickObject(pick);
			}
			if (!pick.rayOutput.HasHit() || length * (1.0f - pick.rayOutput.hitFraction) <= kSightSlack) {
				return true;
			}
			auto* hit = RE::TESHavokUtilities::FindCollidableRef(*pick.rayOutput.rootCollidable);
			return hit && (hit == a_anchor || hit == a_container || hit == game::Player());
		}

		icons::IconRow RowFor(const core::Layout& a_layout, RE::TESObjectREFR* a_ref)
		{
			auto& cached = g_state.rowCache[a_ref->GetFormID()];
			if (cached.age <= 0.0f || cached.age > kIconTTLSeconds) {
				auto row = icons::RowForContainer(a_layout, a_ref, kMaxIcons);
				if (!(row == cached.row)) {
					logger::debug("Overlay: {} icons {}", game::Describe(a_ref), Describe(row));
				}
				cached.row = std::move(row);
				cached.age = 0.0001f;
			}
			return cached.row;
		}

		void PlaceAndLog();

		// The marked displays loaded around the player, whatever the home, range or sight.
		void AddMarks(std::vector<Target>& a_out)
		{
			auto* player = game::Player();
			if (!player) {
				return;
			}
			const auto origin = player->GetPosition();
			for (const auto& [display, mark] : Marks()) {
				auto* ref = game::LookupRef(display);
				auto* anchor = game::LookupRef(mark.anchor);
				if (!ref || !anchor || anchor->IsDisabled() || !anchor->Get3D() || !anchor->GetParentCell() || !anchor->GetParentCell()->IsAttached()) {
					continue;
				}
				if (std::ranges::any_of(a_out, [&](const Target& a_t) { return a_t.formID == ref->GetFormID(); })) {
					continue;
				}
				a_out.push_back({ ref->GetFormID(), anchor->GetFormID(), icons::IconRow{ { mark.icon }, 0 }, origin.GetDistance(anchor->GetPosition()), true });
			}
		}

		void Rescan(bool a_containers)
		{
			g_state.targets.clear();
			const auto current = home::HomeRegistry::Get().Display();
			auto*      player = game::Player();
			if (!a_containers || !current || !current->layout || !player) {
				AddMarks(g_state.targets);
				PlaceAndLog();
				return;
			}
			const auto  settings = Settings::GetSingleton().GetOverlay();
			const auto& layout = *current->layout;
			const auto  origin = player->GetPosition();
			RE::FormID  crosshairId = 0;
			if (const auto target = game::RefFromHandle(events::CrosshairTarget())) {
				crosshairId = target->GetFormID();
			}

			auto pickAnchor = [&](RE::TESObjectREFR* a_container) -> RE::TESObjectREFR* {
				const auto id = a_container->GetFormID();
				const auto it = current->frontsOf.find(id);
				if (it == current->frontsOf.end() || it->second.empty()) {
					return a_container;
				}
				// Prefer the interactive activator the player is aiming at, else the closest enabled front in the cell.
				RE::TESObjectREFR* best = nullptr;
				float              bestDist = std::numeric_limits<float>::max();
				for (const auto frontId : it->second) {
					auto* form = RE::TESForm::LookupByID(frontId);
					auto* front = form ? form->AsReference() : nullptr;
					if (!front || front->IsDisabled() || !front->Get3D() || !front->GetParentCell() || front->GetParentCell()->GetFormID() != current->cellId) {
						continue;
					}
					if (frontId == crosshairId) {
						return front;
					}
					const float dist = origin.GetDistance(front->GetPosition());
					if (dist < bestDist) {
						bestDist = dist;
						best = front;
					}
				}
				return best ? best : a_container;
			};

			auto consider = [&](const core::FormRef& a_ref) {
				auto* container = game::LookupRef(a_ref);
				if (!container || container->IsDisabled()) {
					return;
				}
				// A hidden chest behind a shelf/activator: put the icon on the interactive prompt that opens it.
				auto* ref = pickAnchor(container);
				if (!ref || ref->IsDisabled() || !ref->Get3D() || !ref->GetParentCell() || ref->GetParentCell()->GetFormID() != current->cellId) {
					return;
				}
				const float distance = origin.GetDistance(ref->GetPosition());
				if (distance > settings.radius) {
					return;
				}
				if (settings.requireLineOfSight) {
					// A ray grazing trim or furniture flickers, which made icons blink. Keep an icon for a
					// second after the last "seen".
					const auto now = std::chrono::steady_clock::now();
					if (InSight(ref, container)) {
						g_state.lastSeen[ref->GetFormID()] = now;
					} else if (const auto it = g_state.lastSeen.find(ref->GetFormID());
							   it == g_state.lastSeen.end() || now - it->second > std::chrono::milliseconds(1000)) {
						return;
					}
				}
				auto row = RowFor(layout, container);
				if (row.Empty()) {
					return;
				}
				g_state.targets.push_back({ container->GetFormID(), ref->GetFormID(), std::move(row), distance });
			};
			if (layout.master) {
				consider(*layout.master);
			}
			for (const auto& c : layout.containers) {
				if (!c.ignored) {
					consider(c.ref);
				}
			}
			std::ranges::sort(g_state.targets, {}, &Target::distance);
			if (g_state.targets.size() > static_cast<std::size_t>(settings.maxIcons)) {
				g_state.targets.resize(static_cast<std::size_t>(settings.maxIcons));
			}
			AddMarks(g_state.targets);  // never counted in the limit
			PlaceAndLog();
		}

		void PlaceAndLog()
		{
			// Keep every container in the slot it already has: the order by distance changes constantly as
			// the player moves, and a slot that changes container must reload its icon SWFs.
			{
				std::vector<std::optional<Target>> placed(g_state.targets.size());
				std::vector<Target>                rest;
				for (auto& t : g_state.targets) {
					bool kept = false;
					for (std::size_t i = 0; i < placed.size() && i < g_state.slots.size(); ++i) {
						if (!placed[i] && g_state.slots[i].formID == t.formID) {
							placed[i] = std::move(t);
							kept = true;
							break;
						}
					}
					if (!kept) {
						rest.push_back(std::move(t));
					}
				}
				auto next = rest.begin();
				g_state.targets.clear();
				for (auto& p : placed) {
					g_state.targets.push_back(p ? std::move(*p) : std::move(*next++));
				}
			}

			static std::string       lastSet;
			std::vector<std::string> entries;
			for (const auto& t : g_state.targets) {
				entries.push_back(std::format("{:08X}={}", t.formID, Describe(t.row)));
			}
			std::ranges::sort(entries);  // the set, not the order
			std::string set;
			for (const auto& e : entries) {
				set += e + " ";
			}
			if (set != lastSet) {
				logger::debug("Overlay: {} icon row(s): {}", g_state.targets.size(), set.empty() ? "none"s : set);
				lastSet = std::move(set);
			}
		}

		// The overlay root clip on the HUD movie, created on first use (and again if the HUD movie was
		// reloaded). Looked up by name every frame: no GFxValue is kept across frames.
		bool GetRoot(RE::GFxMovieView* a_movie, RE::GFxValue& a_root)
		{
			RE::GFxValue stage;
			if (!a_movie->GetVariable(&stage, "_root") || !stage.IsDisplayObject()) {
				return false;
			}
			if (stage.GetMember(kRootName, &a_root) && a_root.IsDisplayObject()) {
				return true;
			}
			RE::GFxValue depth;
			stage.Invoke("getNextHighestDepth", &depth);
			const auto d = depth.IsNumber() ? static_cast<std::int32_t>(depth.GetNumber()) : 0x3FFF;
			if (!stage.CreateEmptyMovieClip(&a_root, kRootName, d)) {
				return false;
			}
			g_state.slots.clear();  // a new root means every slot clip is gone too
			return true;
		}

		bool GetChild(RE::GFxValue& a_parent, const std::string& a_name, std::int32_t a_depth, RE::GFxValue& a_child, bool a_create)
		{
			if (a_parent.GetMember(a_name.c_str(), &a_child) && a_child.IsDisplayObject()) {
				return true;
			}
			return a_create && a_parent.CreateEmptyMovieClip(&a_child, a_name.c_str(), a_depth);
		}

		void SetVisible(RE::GFxValue& a_clip, bool a_visible)
		{
			RE::GFxValue::DisplayInfo info;
			info.SetVisible(a_visible);
			a_clip.SetDisplayInfo(info);
		}

		double Number(RE::GFxValue& a_clip, const char* a_member)
		{
			RE::GFxValue v;
			return a_clip.GetMember(a_member, &v) && v.IsNumber() ? v.GetNumber() : 0.0;
		}

		// Loads/labels one icon clip; returns true once it shows `a_icon`. `a_container`, `a_kind` and `a_index` name the clip
		// in the log ("icon 0", "badge 0" of that container's row).
		bool PrepareIcon(RE::GFxMovieView* a_movie, IconState& a_state, RE::GFxValue& a_iconClip, const core::IconRef& a_icon, RE::FormID a_container,
			std::string_view a_kind, std::size_t a_index)
		{
			const std::string source = a_icon.source.empty() ? std::string(core::kSkyUIItemIcons) : a_icon.source;
			if ((!a_state.loading && !a_state.labelSet) || a_state.applied.source != source) {
				const RE::GFxValue path(source.c_str());
				a_iconClip.Invoke("loadMovie", nullptr, &path, 1);
				a_state.applied = a_icon;
				a_state.applied.source = source;
				a_state.loading = true;
				a_state.loadFrames = 0;
				a_state.labelSet = false;
				logger::debug("Overlay: loading icon SWF {}", source);
				return false;
			}
			if (a_state.loading) {
				RE::GFxValue loaded, total;
				a_iconClip.Invoke("getBytesLoaded", &loaded);
				a_iconClip.Invoke("getBytesTotal", &total);
				if (!loaded.IsNumber() || !total.IsNumber() || total.GetNumber() <= 0.0 || loaded.GetNumber() < total.GetNumber()) {
					if (++a_state.loadFrames >= 300) {
						logger::warn("Overlay: icon SWF {} still not loaded after 300 frames (missing file?); shown without it", a_state.applied.source);
						a_state.loading = false;
						a_state.labelSet = true;
						a_state.baseWidth = 0.0;
						a_state.baseHeight = 0.0;
						return true;
					}
					return false;
				}
				a_state.loading = false;
			}
			if (!a_state.labelSet || a_state.applied.label != a_icon.label || a_state.applied.color != a_icon.color) {
				const auto appliedSource = a_state.applied.source;
				if (!icons::IsImage(a_icon)) {
					a_iconClip.GotoAndStop(a_icon.label.c_str());  // an image (the master's logo) has no frames
				} else {
					a_iconClip.SetMember("forceSmoothing", RE::GFxValue(true));  // a scaled bitmap is drawn unfiltered otherwise
				}
				// Its colour, or its art's own: written either way, since the clip may have shown a coloured icon before (a slot
				// reused for another container, a filter's icon falling back to its group's). Logged once per change.
				const auto tint = icons::ApplyTint(a_movie, a_iconClip, a_icon.color);
				const auto want = a_icon.color ? core::FormatIconColor(*a_icon.color) : "own colours"s;
				if (!tint) {
					logger::debug("Overlay: {:08X} {} {} shows '{}' from {}, {} (transform not readable)", a_container, a_kind, a_index, a_icon.label, appliedSource, want);
				} else if (!core::TintShows(*tint, a_icon.color)) {
					logger::warn("Overlay: {:08X} {} {} shows '{}' from {} drawn {}, not {}", a_container, a_kind, a_index, a_icon.label, appliedSource,
						core::DescribeTint(*tint), want);
				} else {
					logger::debug("Overlay: {:08X} {} {} shows '{}' from {}, {}", a_container, a_kind, a_index, a_icon.label, appliedSource, want);
				}
				RE::GFxValue::DisplayInfo info;
				info.SetScale(100.0, 100.0);
				a_iconClip.SetDisplayInfo(info);
				a_state.baseWidth = Number(a_iconClip, "_width");
				a_state.baseHeight = Number(a_iconClip, "_height");
				if (a_state.baseWidth <= 0.0 || a_state.baseHeight <= 0.0) {
					logger::warn("Overlay: label '{}' in {} has no size (label missing from that SWF?)", a_icon.label, appliedSource);
				}
				a_state.applied = a_icon;
				a_state.applied.source = appliedSource;
				a_state.labelSet = true;
			}
			return true;  // shown, or known to have no size (missing label): DrawRow skips those
		}

		// "+N" text, drawn with the game's own font alias so the HUD skin's fontconfig applies.
		bool GetMoreText(RE::GFxValue& a_slot, RE::GFxValue& a_text)
		{
			if (a_slot.GetMember("more", &a_text) && a_text.IsDisplayObject()) {
				return true;
			}
			RE::GFxValue args[6]{ RE::GFxValue("more"), RE::GFxValue(100.0), RE::GFxValue(0.0), RE::GFxValue(0.0), RE::GFxValue(80.0), RE::GFxValue(40.0) };
			a_slot.Invoke("createTextField", nullptr, args, 6);
			if (!a_slot.GetMember("more", &a_text) || !a_text.IsDisplayObject()) {
				return false;
			}
			a_text.SetMember("embedFonts", RE::GFxValue(true));
			a_text.SetMember("html", RE::GFxValue(true));
			a_text.SetMember("selectable", RE::GFxValue(false));
			a_text.SetMember("autoSize", RE::GFxValue("left"));
			return true;
		}

		// Screen anchor: just above the top of the reference's bounds, in HUD movie coordinates.
		// Primitive collision-box activators (e.g. XPRM triggers with no NIF mesh) have worldBound.radius == 0
		// and worldBound.center == (0,0,0), so fall back to the reference's real world position + bound height.
		std::optional<RE::NiPoint3> IconPoint(RE::TESObjectREFR* a_ref)
		{
			auto* node = a_ref->Get3D();
			if (!node) {
				return std::nullopt;
			}
			const auto refPos = a_ref->GetPosition();
			RE::NiPoint3 point;
			const float  radius = node->worldBound.radius;
			const bool   usableBound = radius > 1e-3f && node->worldBound.center.GetDistance(refPos) <= radius + 120.0f;
			if (usableBound) {
				point = node->worldBound.center;
				point.z += radius * 0.8f;
			} else {
				point = refPos;
				const float scale = std::max(0.1f, a_ref->GetScale());
				const float topZ = a_ref->GetBoundMax().z * scale;
				point.z += topZ > 1.0f ? std::clamp(topZ * 0.65f, 10.0f, 70.0f) : 20.0f;
			}
			return point;
		}

		bool Project(RE::TESObjectREFR* a_ref, const RE::GRectF& a_rect, float& a_x, float& a_y)
		{
			auto*      camera = RE::Main::WorldRootCamera();
			const auto anchor = IconPoint(a_ref);
			if (!anchor || !camera) {
				return false;
			}
			const auto point = *anchor;
			float x = 0.0f, y = 0.0f, z = 0.0f;
			const auto& port = camera->GetRuntimeData2().port;
			if (!RE::NiCamera::WorldPtToScreenPt3(camera->GetRuntimeData().worldToCam, port, point, x, y, z, 1e-5f) || z < 0.0f) {
				return false;
			}
			if (x < 0.0f || x > 1.0f || y < 0.0f || y > 1.0f) {
				return false;
			}
			y = 1.0f - y;  // Flash's y axis points down
			a_x = a_rect.left + (a_rect.right - a_rect.left) * x;
			a_y = a_rect.top + (a_rect.bottom - a_rect.top) * y;
			return true;
		}

		void Hide(RE::GFxValue& a_root)
		{
			if (g_state.visible) {
				SetVisible(a_root, false);
				g_state.visible = false;
			}
		}

		// Lays out one container's row, centred above it: icon icon icon +N. Returns false (slot hidden)
		// until every icon in the row has loaded, so the row never jumps around while it fills.
		bool DrawRow(RE::GFxMovieView* a_movie, RE::GFxValue& a_slotClip, Slot& a_slot, const Target& a_target, float a_x, float a_y,
			double a_size)
		{
			const auto& icons = a_target.row.icons;
			a_slot.icons.resize(std::max(a_slot.icons.size(), icons.size()));
			a_slot.badges.resize(a_slot.icons.size());
			std::vector<RE::GFxValue> clips(a_slot.icons.size());
			std::vector<RE::GFxValue> badges(a_slot.icons.size());
			std::vector<bool>         badged(a_slot.icons.size(), false);
			bool                      ready = true;
			for (std::size_t k = 0; k < a_slot.icons.size(); ++k) {
				const bool used = k < icons.size();
				const bool badge = used && icons[k].HasBadge();
				// The badge clip sits above every icon (depth 100 + k), in the icon's bottom-right corner.
				if (GetChild(a_slotClip, std::format("b{}", k), static_cast<std::int32_t>(100 + k), badges[k], badge)) {
					if (badge) {
						// A badge that fails to load is left off; the icon shows without it.
						badged[k] = PrepareIcon(a_movie, a_slot.badges[k], badges[k], icons[k].Badge(), a_target.formID, "badge", k);
						ready = badged[k] && ready;
					} else {
						SetVisible(badges[k], false);
					}
				}
				if (!GetChild(a_slotClip, std::format("i{}", k), static_cast<std::int32_t>(k), clips[k], used)) {
					ready = ready && !used;
					continue;
				}
				if (!used) {
					SetVisible(clips[k], false);
					continue;
				}
				ready = PrepareIcon(a_movie, a_slot.icons[k], clips[k], icons[k], a_target.formID, "icon", k) && ready;
			}
			if (!ready) {
				return false;
			}

			const double gap = a_size * 0.25;
			RE::GFxValue more;
			double       moreWidth = 0.0;
			const bool   hasMore = a_target.row.extra > 0 && GetMoreText(a_slotClip, more);
			if (hasMore) {
				const auto px = static_cast<int>(std::lround(a_size * 0.6));
				const auto html = std::format("<font face='$EverywhereMediumFont' size='{}' color='#FFFFFF'>+{}</font>", px, a_target.row.extra);
				more.SetTextHTML(html.c_str());
				moreWidth = Number(more, "textWidth") + 4.0;
			} else if (a_slotClip.GetMember("more", &more) && more.IsDisplayObject()) {
				SetVisible(more, false);
			}

			std::size_t  shown = 0;
			for (std::size_t k = 0; k < icons.size(); ++k) {
				if (a_slot.icons[k].baseWidth > 0.0 && a_slot.icons[k].baseHeight > 0.0) {
					++shown;
				}
			}
			const double total = shown * a_size + (shown > 1 ? (shown - 1) * gap : 0.0) + (hasMore ? gap + moreWidth : 0.0);
			double       cursor = -total / 2.0;
			for (std::size_t k = 0; k < icons.size(); ++k) {
				const auto&  st = a_slot.icons[k];
				if (st.baseWidth <= 0.0 || st.baseHeight <= 0.0) {
					SetVisible(clips[k], false);  // no such label in that SWF: skip it, show the rest
					if (badged[k]) {
						SetVisible(badges[k], false);
					}
					continue;
				}
				const double scale = 100.0 * a_size / std::max(st.baseWidth, st.baseHeight);
				const double w = st.baseWidth * scale / 100.0, h = st.baseHeight * scale / 100.0;
				RE::GFxValue::DisplayInfo info;
				info.SetScale(scale, scale);
				info.SetPosition(cursor + (a_size - w) / 2.0, -h);  // icons sit on the row's baseline
				info.SetVisible(true);
				clips[k].SetDisplayInfo(info);
				if (badged[k]) {
					// Half the icon's size, its bottom-right corner on the icon cell's.
					const auto& bs = a_slot.badges[k];
					if (bs.baseWidth > 0.0 && bs.baseHeight > 0.0) {
						const double bscale = 100.0 * (a_size / 2.0) / std::max(bs.baseWidth, bs.baseHeight);
						const double bw = bs.baseWidth * bscale / 100.0, bh = bs.baseHeight * bscale / 100.0;
						RE::GFxValue::DisplayInfo binfo;
						binfo.SetScale(bscale, bscale);
						binfo.SetPosition(cursor + a_size - bw, -bh);
						binfo.SetVisible(true);
						badges[k].SetDisplayInfo(binfo);
					} else {
						SetVisible(badges[k], false);
					}
				}
				cursor += a_size + gap;
			}
			if (hasMore) {
				RE::GFxValue::DisplayInfo info;
				info.SetPosition(cursor, -a_size / 2.0 - Number(more, "_height") / 2.0);
				info.SetVisible(true);
				more.SetDisplayInfo(info);
			}
			RE::GFxValue::DisplayInfo info;
			info.SetPosition(a_x, a_y);
			a_slotClip.SetDisplayInfo(info);
			return true;
		}

		void Update(RE::HUDMenu* a_menu, float a_interval)
		{
			auto* movie = a_menu ? a_menu->uiMovie.get() : nullptr;
			if (!movie) {
				return;
			}
			RE::GFxValue root;
			if (!GetRoot(movie, root)) {
				return;
			}
			// Bisecting the hang at some cell changes: the first frame in a new cell logs its start and end (debug).
			auto*      frameCell = game::Player() ? game::Player()->GetParentCell() : nullptr;
			const auto frameCellId = frameCell ? frameCell->GetFormID() : 0;
			const bool firstFrame = frameCellId != g_state.frameCell;
			if (firstFrame) {
				g_state.frameCell = frameCellId;
				logger::debug("Overlay: first frame in {}: start", frameCell ? game::Describe(frameCell) : "no cell"s);
			}
			struct FrameDone
			{
				bool on;
				~FrameDone()
				{
					if (on) {
						logger::debug("Overlay: first frame: done");
					}
				}
			} frameDone{ firstFrame };
			const auto settings = Settings::GetSingleton().GetOverlay();
			bool       anyMark = false;
			{
				std::scoped_lock lock(g_marksLock);
				anyMark = !g_marks.empty();
			}
			if ((!settings.enabled && !anyMark) || !OverlayAllowed()) {
				Hide(root);
				return;
			}

			for (auto& [id, cached] : g_state.rowCache) {
				if (cached.age > 0.0f) {
					cached.age += a_interval;
				}
			}
			g_state.sinceRescan += a_interval;
			if (g_state.sinceRescan >= kRescanSeconds) {
				g_state.sinceRescan = 0.0f;
				Rescan(settings.enabled);
			}
			if (g_state.targets.empty()) {
				Hide(root);
				return;
			}
			if (!g_state.visible) {
				SetVisible(root, true);
				g_state.visible = true;
			}

			const auto rect = movie->GetVisibleFrameRect();
			if (g_state.slots.size() < g_state.targets.size()) {
				g_state.slots.resize(g_state.targets.size());
			}
			for (std::size_t i = 0; i < g_state.slots.size(); ++i) {
				RE::GFxValue slotClip;
				const bool   active = i < g_state.targets.size();
				if (!GetChild(root, std::format("s{}", i), static_cast<std::int32_t>(i), slotClip, active)) {
					continue;
				}
				if (!active) {
					SetVisible(slotClip, false);
					continue;
				}
				auto&       slot = g_state.slots[i];
				const auto& target = g_state.targets[i];
				if (slot.formID != target.formID) {
					slot.formID = target.formID;
				}
				auto* form = RE::TESForm::LookupByID(target.anchor);
				auto* ref = form ? form->AsReference() : nullptr;
				float x = 0.0f, y = 0.0f;
				// Shrinks to half size and fades to 40% at the edge of the radius.
				const float  t = target.marked ? 0.0f : std::clamp(target.distance / settings.radius, 0.0f, 1.0f);
				const double size = settings.iconSize * (1.0 - 0.5 * t);
				if (!ref || !Project(ref, rect, x, y) || !DrawRow(movie, slotClip, slot, target, x, y, size)) {
					SetVisible(slotClip, false);
					continue;
				}
				RE::GFxValue::DisplayInfo info;
				info.SetAlpha(100.0 - 60.0 * t);
				info.SetVisible(true);
				slotClip.SetDisplayInfo(info);
			}
		}

		struct AdvanceMovie
		{
			static void Thunk(RE::HUDMenu* a_this, float a_interval, std::uint32_t a_currentTime)
			{
				_original(a_this, a_interval, a_currentTime);
				Update(a_this, a_interval);
			}
			static inline REL::Relocation<decltype(Thunk)> _original;
		};
	}

	void SetMarked(const core::FormRef& a_display, bool a_on)
	{
		if (!a_on) {
			std::scoped_lock lock(g_marksLock);
			if (g_marks.erase(a_display)) {
				logger::debug("Overlay: unmarked {}", a_display.ToString());
			}
			return;
		}
		auto*      ref = game::LookupRef(a_display);
		const auto found = ref ? game::InspectDisplay(ref) : std::nullopt;
		if (!found) {
			logger::debug("Overlay: {} is no display here; not marked", a_display.ToString());
			return;
		}
		const RE::FormID lid = found->kind == core::DisplayKind::Rack ? game::CaseOf(*found) : 0;
		// Its kind's icon, the one the page shows beside the switch (the player looks for a rack, not for what is on it);
		// without that image, the player's own icon for what it holds: its first category, else its kind's.
		Mark mark{ .icon = icons::ForDisplayMark(MarkIconKey(found->kind, lid != 0)), .anchor = a_display };
		const auto& layout = home::HomeRegistry::Get().Display();
		if (mark.icon.Empty() && layout && layout->layout) {
			for (const auto& d : layout->layout->displays) {
				if (d.ref == a_display && !d.categories.empty()) {
					mark.icon = icons::ForPattern(d.categories.front());
					break;
				}
			}
		}
		if (mark.icon.Empty()) {
			switch (found->kind) {
			case core::DisplayKind::Rack:
				// A shield plaque's key is its shield rack, but the plaque shows weapons too.
				mark.icon = icons::ForCategory(found->rack == core::RackType::Shield && !game::PlaqueOf(*found) ? "armor.shields" :
				                               found->rack == core::RackType::Dagger                            ? "weapons.daggers" :
				                                                                                                  "weapons");
				break;
			case core::DisplayKind::Mannequin:
				mark.icon = icons::ForCategory("armor");
				break;
			case core::DisplayKind::Bookshelf:
				mark.icon = icons::ForCategory("books");
				break;
			default:
				mark.icon = icons::ForPattern("*");
				break;
			}
		}
		if (found->kind == core::DisplayKind::Rack) {
			// A slot of a display case: over the case's glass lid, the thing the player sees.
			auto* lidRef = lid ? RE::TESForm::LookupByID<RE::TESObjectREFR>(lid) : nullptr;
			auto* trigger = found->trigger ? RE::TESForm::LookupByID<RE::TESObjectREFR>(found->trigger) : nullptr;
			if (auto* anchor = lidRef ? lidRef : trigger) {
				mark.anchor = game::ToFormRef(anchor).value_or(a_display);
			}
		}
		logger::debug("Overlay: marked {} ({})", a_display.ToString(), mark.icon.label);
		std::scoped_lock lock(g_marksLock);
		g_marks[a_display] = std::move(mark);
	}

	bool IsMarked(const core::FormRef& a_display)
	{
		std::scoped_lock lock(g_marksLock);
		return g_marks.contains(a_display);
	}

	std::string_view MarkIconKey(core::DisplayKind a_kind, bool a_inCase) noexcept
	{
		return a_inCase ? core::DisplayKindName(core::DisplayKind::Case) : core::DisplayKindName(a_kind);
	}

	void Install()
	{
		// Installed even when disabled: [Overlay] bEnabled is read every frame so it can be toggled live.
		if (REL::Module::IsVR()) {
			logger::info("Overlay: not available on VR");
			return;
		}
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_HUDMenu[0] };
		AdvanceMovie::_original = vtbl.write_vfunc(0x5, AdvanceMovie::Thunk);
		logger::info("Overlay: HUDMenu::AdvanceMovie hooked");
	}
}
