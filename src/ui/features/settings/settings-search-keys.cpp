#include "ui/features/settings/settings-search-keys.h"

#include <QHash>

namespace kai::ui {

QStringList settingsSearchKeys(const QString &pageId)
{
    static const QHash<QString, QStringList> keys = {
        {QStringLiteral("system"),
         {
          QStringLiteral("settings.group.startup"), QStringLiteral("settings.language"),
          QStringLiteral("settings.autostart.label"), QStringLiteral("settings.autostart.hint")
         }},
        {QStringLiteral("window"),
         {
          QStringLiteral("settings.group.window_open"), QStringLiteral("settings.window.open_as"),
          QStringLiteral("settings.window.size"), QStringLiteral("settings.window.maximized"),
          QStringLiteral("settings.window.fullscreen"), QStringLiteral("settings.window.remember"),
          QStringLiteral("settings.window.custom"), QStringLiteral("settings.window.size_format"),
          QStringLiteral("settings.window.width"), QStringLiteral("settings.window.height"),
          QStringLiteral("settings.window.size_label"), QStringLiteral("settings.group.window_behavior"),
          QStringLiteral("settings.window.start_visible"), QStringLiteral("settings.window.start_visible.tip"),
          QStringLiteral("settings.window.auto_hide"), QStringLiteral("settings.window.auto_hide.tip")
         }},
        {QStringLiteral("documents"),
         {
          QStringLiteral("settings.group.images"), QStringLiteral("settings.remote_images.label"),
          QStringLiteral("settings.remote_images.hint")
         }},
        {QStringLiteral("updates"),
         {
          QStringLiteral("settings.group.updates"), QStringLiteral("updates.settings.auto_check"),
          QStringLiteral("updates.settings.include_betas"), QStringLiteral("updates.settings.check_now")
         }},
        {QStringLiteral("theme"),
         {
          QStringLiteral("settings.group.theme"), QStringLiteral("settings.theme.import"),
          QStringLiteral("settings.theme.import.tip"), QStringLiteral("settings.active_theme"),
          QStringLiteral("settings.group.interface_style"), QStringLiteral("settings.density"),
          QStringLiteral("settings.density.comfortable"), QStringLiteral("settings.density.compact"),
          QStringLiteral("settings.density.hint"), QStringLiteral("settings.corners"), QStringLiteral("settings.borderless"), QStringLiteral("settings.acrylic"),
          QStringLiteral("settings.corner.straight"), QStringLiteral("settings.corner.soft"),
          QStringLiteral("settings.corner.rounded")
         }},
        {QStringLiteral("actionbars"),
         {
          QStringLiteral("settings.group.action_positions"), QStringLiteral("settings.action_groups.upper"),
          QStringLiteral("settings.action_groups.bottom"), QStringLiteral("settings.action_groups.left"),
          QStringLiteral("settings.action_groups.side"), QStringLiteral("settings.action_groups.hidden"),
          QStringLiteral("settings.action_groups.item"), QStringLiteral("settings.action_groups.display"),
          QStringLiteral("settings.action_groups.execution")
         }},
        {QStringLiteral("treebehavior"),
         {
          QStringLiteral("settings.group.selection"), QStringLiteral("settings.smart_focus.label"),
          QStringLiteral("settings.smart_focus.hint"), QStringLiteral("settings.inline_actions.label"),
          QStringLiteral("settings.inline_actions.hint"), QStringLiteral("settings.group.visibility"),
          QStringLiteral("settings.show_hidden")
         }},
        {QStringLiteral("treelook"),
         {
          QStringLiteral("settings.group.tree_style"), QStringLiteral("settings.tree_look"),
          QStringLiteral("settings.tree_look.classic"), QStringLiteral("settings.tree_look.explorer"),
          QStringLiteral("settings.tree_lines"), QStringLiteral("settings.tree_lines.native"),
          QStringLiteral("settings.tree_lines.none"), QStringLiteral("settings.tree_lines.continuous"),
          QStringLiteral("settings.group.folder_tabs"), QStringLiteral("settings.tree_folder_cards"),
          QStringLiteral("settings.tree.tabs_position"),
          QStringLiteral("settings.tree.side_tabs_auto_width"), QStringLiteral("settings.group.background"),
          QStringLiteral("settings.commands_background.placeholder"),
          QStringLiteral("settings.commands_background.browse"), QStringLiteral("settings.commands_background.clear"),
          QStringLiteral("settings.commands_background.image"), QStringLiteral("settings.commands_background.filter"),
          QStringLiteral("settings.commands_background.opacity"), QStringLiteral("settings.output.tabs_position.top"),
          QStringLiteral("settings.output.tabs_position.bottom"),
          QStringLiteral("settings.output.tabs_position.left"), QStringLiteral("settings.output.tabs_position.right")
         }},
        {QStringLiteral("outputview"),
         {
          QStringLiteral("settings.group.output_text"), QStringLiteral("settings.output.line_numbers"),
          QStringLiteral("settings.output.wrap"), QStringLiteral("settings.output.timestamps"),
          QStringLiteral("settings.output.compact"), QStringLiteral("settings.output.auto_scroll"),
          QStringLiteral("settings.output.font_size"), QStringLiteral("settings.output.font_size.theme")
         }},
        {QStringLiteral("outputtabs"),
         {
          QStringLiteral("settings.group.output_tabs"), QStringLiteral("settings.output.tabs_position"),
          QStringLiteral("settings.output.hide_finished"), QStringLiteral("settings.output.tabs_position.top"),
          QStringLiteral("settings.output.tabs_position.bottom"),
          QStringLiteral("settings.output.tabs_position.left"), QStringLiteral("settings.output.tabs_position.right")
         }},
        {QStringLiteral("processes"),
         {
          QStringLiteral("settings.group.stop"), QStringLiteral("settings.graceful_stop_timeout"),
          QStringLiteral("settings.graceful_stop_timeout.hint"), QStringLiteral("settings.group.log"),
          QStringLiteral("settings.output_max_log_size")
         }},
        {QStringLiteral("languages"),
         {
          QStringLiteral("settings.group.languages"), QStringLiteral("settings.languages.hint"),
          QStringLiteral("settings.languages.python"), QStringLiteral("settings.languages.python.tip"),
          QStringLiteral("settings.languages.node"), QStringLiteral("settings.languages.node.tip"),
          QStringLiteral("settings.languages.php"), QStringLiteral("settings.languages.php.tip")
         }},
        {QStringLiteral("notifications"),
         {
          QStringLiteral("settings.notifications.hint"), QStringLiteral("settings.group.notifications"),
          QStringLiteral("settings.notifications.enabled"), QStringLiteral("settings.notifications.events_section"),
          QStringLiteral("settings.notifications.on_command_failure"),
          QStringLiteral("settings.notifications.on_command_failure.tip"),
          QStringLiteral("settings.notifications.on_background_crash"),
          QStringLiteral("settings.notifications.on_background_success"),
          QStringLiteral("settings.notifications.on_config_recovered"),
          QStringLiteral("settings.notifications.on_config_recovered.tip"),
          QStringLiteral("settings.notifications.on_first_error_in_formatted_output"),
          QStringLiteral("settings.notifications.on_first_error_in_formatted_output.tip"),
          QStringLiteral("settings.notifications.even_when_focused"),
          QStringLiteral("settings.notifications.even_when_focused.tip")
         }},
        {QStringLiteral("panels"),
         {
          QStringLiteral("settings.layout.panels"), QStringLiteral("settings.layout.restore"),
          QStringLiteral("settings.layout.grid.title"), QStringLiteral("settings.layout.grid.cols"),
          QStringLiteral("settings.layout.grid.rows"), QStringLiteral("settings.layout.grid.expand.vertical"),
          QStringLiteral("settings.layout.grid.expand.horizontal"), QStringLiteral("settings.layout.grid.expand.fit"),
          QStringLiteral("settings.layout.grid.expansion")
         }},
        {QStringLiteral("identification"),
         {
          QStringLiteral("settings.identification.commands"), QStringLiteral("settings.identification.http_verb"),
          QStringLiteral("settings.identification.http_verb.tip"),
          QStringLiteral("settings.identification.script_language"),
          QStringLiteral("settings.identification.script_language.tip"),
          QStringLiteral("settings.identification.pipeline"), QStringLiteral("settings.identification.folder"),
          QStringLiteral("settings.identification.collection"),
          QStringLiteral("settings.identification.items"), QStringLiteral("settings.identification.note"),
          QStringLiteral("settings.identification.note.tip"),
          QStringLiteral("settings.identification.folder_project"),
          QStringLiteral("settings.identification.folder_project.tip"),
          QStringLiteral("settings.identification.folder_http_collection"),
          QStringLiteral("settings.identification.folder_http_collection.tip")
         }},
        {QStringLiteral("globalshortcuts"),
         {
          QStringLiteral("settings.shortcuts.section.global"), QStringLiteral("settings.shortcut.global"),
          QStringLiteral("settings.shortcut.global.hint"), QStringLiteral("settings.shortcut.palette"),
          QStringLiteral("settings.shortcut.palette.hint"), QStringLiteral("settings.shortcut.ai_chat_global"),
          QStringLiteral("settings.shortcut.ai_chat_global.hint"), QStringLiteral("settings.shortcuts.reset")
         }},
        {QStringLiteral("shortcuts"),
         {
          QStringLiteral("settings.shortcuts.search.placeholder"), QStringLiteral("settings.shortcuts.section.app"),
          QStringLiteral("settings.shortcuts.column_action"), QStringLiteral("settings.shortcuts.column_bindings"),
          QStringLiteral("settings.shortcuts.remove_binding_tooltip"),
          QStringLiteral("settings.shortcuts.add_binding_tooltip"), QStringLiteral("settings.shortcut.next_tab"),
          QStringLiteral("settings.shortcut.next_tab.desc"), QStringLiteral("settings.shortcut.previous_tab"),
          QStringLiteral("settings.shortcut.previous_tab.desc"), QStringLiteral("settings.shortcut.edit_item"),
          QStringLiteral("settings.shortcut.edit_item.desc"), QStringLiteral("settings.shortcut.delete_item"),
          QStringLiteral("settings.shortcut.delete_item.desc"), QStringLiteral("settings.shortcut.new_folder"),
          QStringLiteral("settings.shortcut.new_folder.desc"), QStringLiteral("settings.shortcut.new_command"),
          QStringLiteral("settings.shortcut.new_command.desc"), QStringLiteral("settings.shortcut.quit"),
          QStringLiteral("settings.shortcut.quit.desc"), QStringLiteral("settings.shortcut.toggle_search"),
          QStringLiteral("settings.shortcut.toggle_search.desc"), QStringLiteral("settings.shortcut.context_menu"),
          QStringLiteral("settings.shortcut.context_menu.desc"), QStringLiteral("settings.shortcut.focus_output"),
          QStringLiteral("settings.shortcut.focus_output.desc"), QStringLiteral("settings.shortcut.next_output"),
          QStringLiteral("settings.shortcut.next_output.desc"), QStringLiteral("settings.shortcut.previous_output"),
          QStringLiteral("settings.shortcut.previous_output.desc"),
          QStringLiteral("settings.shortcut.toggle_edit_mode"),
          QStringLiteral("settings.shortcut.toggle_edit_mode.desc"), QStringLiteral("settings.shortcut.hide_window"),
          QStringLiteral("settings.shortcut.hide_window.desc"), QStringLiteral("settings.shortcut.command_palette"),
          QStringLiteral("settings.shortcut.command_palette.desc"), QStringLiteral("settings.shortcut.ai_chat"),
          QStringLiteral("settings.shortcut.ai_chat.desc"), QStringLiteral("settings.shortcut.focus_panel_1"),
          QStringLiteral("settings.shortcut.focus_panel.desc"), QStringLiteral("settings.shortcut.focus_panel_2"),
          QStringLiteral("settings.shortcut.focus_panel_3"), QStringLiteral("settings.shortcut.focus_panel_4"),
          QStringLiteral("settings.shortcut.focus_panel_5"), QStringLiteral("settings.shortcut.focus_panel_6"),
          QStringLiteral("settings.shortcut.focus_panel_7"), QStringLiteral("settings.shortcut.focus_panel_8"),
          QStringLiteral("settings.shortcut.focus_panel_9"), QStringLiteral("settings.shortcut.next_panel"),
          QStringLiteral("settings.shortcut.next_panel.desc"), QStringLiteral("settings.shortcut.previous_panel"),
          QStringLiteral("settings.shortcut.previous_panel.desc"), QStringLiteral("settings.shortcut.maximize_panel"),
          QStringLiteral("settings.shortcut.maximize_panel.desc"),
          QStringLiteral("settings.shortcut.rearrange_panels"),
          QStringLiteral("settings.shortcut.rearrange_panels.desc"),
          QStringLiteral("settings.shortcut.restore_layout"), QStringLiteral("settings.shortcut.restore_layout.desc"),
          QStringLiteral("settings.shortcut.new_collection"), QStringLiteral("settings.shortcut.new_collection.desc"),
          QStringLiteral("settings.shortcut.edit_folder"), QStringLiteral("settings.shortcut.edit_folder.desc"),
          QStringLiteral("settings.shortcut.edit_body"), QStringLiteral("settings.shortcut.edit_body.desc"),
          QStringLiteral("settings.shortcut.play"), QStringLiteral("settings.shortcut.play.desc"),
          QStringLiteral("settings.shortcut.stop"), QStringLiteral("settings.shortcut.stop.desc"),
          QStringLiteral("settings.shortcut.force_stop"), QStringLiteral("settings.shortcut.force_stop.desc"),
          QStringLiteral("settings.shortcut.reset"), QStringLiteral("settings.shortcut.reset.desc"),
          QStringLiteral("settings.shortcut.expand_selected"),
          QStringLiteral("settings.shortcut.expand_selected.desc"),
          QStringLiteral("settings.shortcut.collapse_selected"),
          QStringLiteral("settings.shortcut.collapse_selected.desc"), QStringLiteral("settings.shortcut.expand_all"),
          QStringLiteral("settings.shortcut.expand_all.desc"), QStringLiteral("settings.shortcut.collapse_all"),
          QStringLiteral("settings.shortcut.collapse_all.desc"), QStringLiteral("settings.shortcut.hide_selected"),
          QStringLiteral("settings.shortcut.hide_selected.desc"), QStringLiteral("settings.shortcut.show_hidden"),
          QStringLiteral("settings.shortcut.show_hidden.desc"), QStringLiteral("settings.shortcut.show_running_only"),
          QStringLiteral("settings.shortcut.show_running_only.desc"), QStringLiteral("settings.shortcuts.reset")
         }},
        {QStringLiteral("terminals"),
         {
          QStringLiteral("terminals.drag_hint"), QStringLiteral("settings.group.terminals"),
          QStringLiteral("terminals.page.subtitle"), QStringLiteral("terminals.add"),
          QStringLiteral("terminal_targets.preset.wsl"), QStringLiteral("terminal_profile.kind.docker"),
          QStringLiteral("terminal_targets.preset.powershell"), QStringLiteral("terminal_targets.preset.local_shell"),
          QStringLiteral("terminals.add_blank"), QStringLiteral("terminal_targets.field.is_default"),
          QStringLiteral("terminals.set_default")
         }},
        {QStringLiteral("actions"),
         {
          QStringLiteral("settings.group.actions"), QStringLiteral("settings.actions.hint"),
          QStringLiteral("actions_editor.add")
         }},
        {QStringLiteral("kip"),
         {
          QStringLiteral("settings.kip.timeouts"), QStringLiteral("settings.kip.hint"),
          QStringLiteral("settings.kip.handshake_timeout"), QStringLiteral("settings.kip.handshake_timeout.hint"),
          QStringLiteral("settings.kip.change_timeout"), QStringLiteral("settings.kip.change_timeout.hint"),
          QStringLiteral("settings.kip.cancel_grace"), QStringLiteral("settings.kip.cancel_grace.hint"),
          QStringLiteral("settings.kip.behavior"), QStringLiteral("settings.kip.remember_answers"),
          QStringLiteral("settings.kip.remember_answers.tip"), QStringLiteral("settings.kip.expand_details"),
          QStringLiteral("settings.kip.expand_details.tip"), QStringLiteral("settings.kip.detached_mode"),
          QStringLiteral("settings.kip.detached_mode.tip"), QStringLiteral("settings.kip.detached_mode.hint"),
          QStringLiteral("settings.kip.clear_remembered"), QStringLiteral("settings.kip.clear_remembered.tip"),
          QStringLiteral("settings.kip.cleared"), QStringLiteral("settings.kip.cleared_none"),
          QStringLiteral("settings.kip.detached_mode.preference"),
          QStringLiteral("settings.kip.detached_mode.normal"), QStringLiteral("settings.kip.detached_mode.maximized"),
          QStringLiteral("settings.kip.detached_mode.fullscreen")
         }},
        {QStringLiteral("capture"),
         {
          QStringLiteral("settings.screenshot.group.general"), QStringLiteral("settings.screenshot.enabled"),
          QStringLiteral("settings.screenshot.group.capture"),
          QStringLiteral("settings.screenshot.default_mode.current"),
          QStringLiteral("settings.screenshot.default_mode.all"), QStringLiteral("settings.screenshot.default_mode"),
          QStringLiteral("settings.screenshot.delay"), QStringLiteral("settings.screenshot.hide_kai_windows")
         }},
        {QStringLiteral("captureshortcuts"),
         {
          QStringLiteral("settings.screenshot.group.shortcuts"), QStringLiteral("settings.screenshot.hotkey.wayland"),
          QStringLiteral("settings.screenshot.copy_command"), QStringLiteral("settings.screenshot.global_shortcuts"),
          QStringLiteral("settings.screenshot.hotkey.ocr"), QStringLiteral("settings.screenshot.hotkey.gui"),
          QStringLiteral("settings.screenshot.hotkey.gui_current"),
          QStringLiteral("settings.screenshot.hotkey.gui_all"), QStringLiteral("settings.screenshot.hotkey.screen"),
          QStringLiteral("settings.screenshot.hotkey.full")
         }},
        {QStringLiteral("capturesave"),
         {
          QStringLiteral("settings.screenshot.group.save"), QStringLiteral("settings.screenshot.save_dir.ask"),
          QStringLiteral("settings.screenshot.save_dir.pick"), QStringLiteral("settings.screenshot.save_dir"),
          QStringLiteral("settings.screenshot.filename_pattern"), QStringLiteral("settings.screenshot.format"),
          QStringLiteral("settings.screenshot.jpg_quality"), QStringLiteral("settings.screenshot.group.after"),
          QStringLiteral("settings.screenshot.primary_action"), QStringLiteral("settings.screenshot.copy_path"),
          QStringLiteral("settings.screenshot.notify"), QStringLiteral("settings.screenshot.history_size"),
          QStringLiteral("settings.screenshot.primary_action.copy"),
          QStringLiteral("settings.screenshot.primary_action.save"),
          QStringLiteral("settings.screenshot.primary_action.copy_and_save"),
          QStringLiteral("settings.screenshot.primary_action.ask")
         }},
        {QStringLiteral("captureeditor"),
         {
          QStringLiteral("settings.screenshot.group.annotation"),
          QStringLiteral("settings.screenshot.use_theme_color"), QStringLiteral("settings.screenshot.color"),
          QStringLiteral("settings.screenshot.thickness"), QStringLiteral("settings.screenshot.group.interface"),
          QStringLiteral("settings.screenshot.show_hints"), QStringLiteral("settings.screenshot.show_magnifier"),
          QStringLiteral("settings.screenshot.side_panel_open"), QStringLiteral("settings.screenshot.dim_opacity"),
          QStringLiteral("settings.screenshot.remember_selection")
         }},
        {QStringLiteral("aiproviders"),
         {
          QStringLiteral("ai.settings.providers"), QStringLiteral("ai.settings.empty"),
          QStringLiteral("ai.settings.add"), QStringLiteral("ai.settings.default"), QStringLiteral("ai.badge.local"),
          QStringLiteral("ai.settings.incomplete")
         }},
        {QStringLiteral("aimcp"),
         {
          QStringLiteral("ai.mcp.title"), QStringLiteral("ai.mcp.enable"), QStringLiteral("ai.mcp.enable.tip"),
          QStringLiteral("ai.mcp.hide_secrets"), QStringLiteral("ai.mcp.copy"), QStringLiteral("ai.mcp.new_token")
         }},
        {QStringLiteral("aiassistant"),
         {
          QStringLiteral("ai.settings.max_steps"), QStringLiteral("ai.settings.instructions.placeholder"),
          QStringLiteral("ai.settings.instructions"), QStringLiteral("ai.settings.history"),
          QStringLiteral("ai.settings.clear"), QStringLiteral("ai.settings.clear.title"),
          QStringLiteral("ai.settings.clear.body"), QStringLiteral("ai.settings.history.count")
         }},
        {QStringLiteral("store"),
         {
          QStringLiteral("store.settings.providers"), QStringLiteral("store.settings.empty"),
          QStringLiteral("store.settings.add"), QStringLiteral("store.settings.clear_cache"),
          QStringLiteral("store.settings.cache_cleared"), QStringLiteral("store.settings.disabled")
         }},
        {QStringLiteral("storage"),
         {
          QStringLiteral("storage.copy_suffix"), QStringLiteral("storage.copy_suffix_n"),
          QStringLiteral("storage.filter.placeholder"), QStringLiteral("storage.immediate_hint"),
          QStringLiteral("storage.select_all"), QStringLiteral("storage.clear_selection"),
          QStringLiteral("storage.table.name"), QStringLiteral("storage.table.type"),
          QStringLiteral("storage.table.location"), QStringLiteral("storage.table.actions"),
          QStringLiteral("storage.duplicate_selected"), QStringLiteral("storage.delete_selected"),
          QStringLiteral("storage.location.none"), QStringLiteral("storage.kind.all"),
          QStringLiteral("storage.kind.commands"), QStringLiteral("storage.kind.http"),
          QStringLiteral("storage.kind.pipelines"), QStringLiteral("storage.kind.folders"),
          QStringLiteral("storage.kind.collections"), QStringLiteral("storage.kind.notes"),
          QStringLiteral("storage.row.duplicate_tip"), QStringLiteral("storage.row.delete_tip"),
          QStringLiteral("storage.badge.pipeline"), QStringLiteral("storage.badge.shell"),
          QStringLiteral("storage.badge.folder"), QStringLiteral("storage.folder.children_count"),
          QStringLiteral("storage.badge.collection"), QStringLiteral("storage.item_with_sublabel"),
          QStringLiteral("storage.collection.entries_count"), QStringLiteral("storage.badge.note"),
          QStringLiteral("storage.count.total"), QStringLiteral("storage.count.filtered"),
          QStringLiteral("storage.selection_count"), QStringLiteral("storage.confirm_delete.folders"),
          QStringLiteral("storage.confirm_delete.collections"), QStringLiteral("storage.confirm_delete.notes"),
          QStringLiteral("storage.confirm_delete.commands"), QStringLiteral("storage.confirm_delete.items"),
          QStringLiteral("delete.confirm.title")
         }},
    };
    return keys.value(pageId);
}

} // namespace kai::ui
