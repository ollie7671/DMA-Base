# ref -> GojiWare full parity map (working doc)

Sources (all local, ref payload is offline):
- `ref\Marathon Configs\Marathon.ini` (2869 settings keys) — full feature/setting inventory.
- `ref-live-capture\2026-12-21-live-ref\` — live HTTP snapshot pulled while ref was running.
- ref payload decompile (`%TEMP%\opencode\bones\ref_payload_new.dll`, Ghidra `ghidra_ref_new`).

ref feature groups (state line): esp, enemy, team, ai, ai_icons, chams, team_chams, ai_chams,
skeleton, team_skeleton, ai_skeleton, loot, loot_items, hide_opened, player_list, birds,
mines, turrets, radar, radar_ai, radar_team, aimbot, triggerbot, combat hides
(combat_hide_players/team/ai/alarms/loot/radar), hide_in_menus, hide_outside, settings_menu,
hide_mouse, behind_ui, fps_cap, performance_widget.

ini key groups: wpn*, col*, radar*, aimbot*, world*, loot*, aim*, team*, contract*, ai*,
trigger*, enemy*, warn*, plist*, vis*, esp*, combat*, crosshair*, kmnet*, fps*, dmaperf*,
hide*, makcu*, accent/header/border/bg/damage/vischeck/keybind/ability/rgb/menu/chams/facing/
player/shell/custom/display/refresh/box/snaplines/skeleton/max/friendly/show/debug/selected/keys.

GojiWare status vs ref:
- Player skeleton/names/team: done (name cluster dynamic sweep needs verifying full roster).
- AI ESP + AI skeletons + AI names: done.
- Loot: lane + record scan done; names partially (colleague TSV tables); edge child nameDefTag
  lookup still open; stale master-pool duplicate filter needed.
- Configs (auto-save, named configs, share/import): GojiWare has its own; ref ini keys need mapping.
- Open parity items: dead/life state + downed, player HP/shield (player stat table), shell/
  backpack/weapon info, name sweep, doors/quests/birds/mines/turrets, vischeck (Embree .vis),
  chams, radar maps, aimbot/triggerbot parity, combat hides, hide in menus, behind UI, FPS cap.
