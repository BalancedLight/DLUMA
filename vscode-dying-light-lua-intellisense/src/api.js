const vscode = require('vscode');
const generated = require('./generated-api.json');

const functionKind = vscode.CompletionItemKind.Function;
const methodKind = vscode.CompletionItemKind.Method;
const moduleKind = vscode.CompletionItemKind.Module;

function api(label, signature, documentation, options = {}) {
    return {
        label,
        signature,
        documentation,
        kind: functionKind,
        detail: 'DLUMA API 1.0',
        status: 'implemented',
        ...options,
    };
}

function namespace(label, documentation) {
    return api(label, `dluma.${label}`, documentation, {
        kind: moduleKind,
        detail: 'DLUMA API 1.0 namespace',
    });
}

const contracts = new Map(generated.operations.map(operation => [operation.id, operation]));

function operation(id, signature, parameters = [], options = {}) {
    const contract = contracts.get(id);
    if (!contract) throw new Error(`Missing generated DLUMA API operation: ${id}`);
    const lastName = contract.name.split(/[.:]/).at(-1);
    return api(options.label || lastName, signature, contract.documentation, {
        parameters,
        operationId: id,
        numericId: contract.numeric_id,
        capability: contract.capability,
        permission: contract.access[0],
        access: contract.access,
        scopes: contract.scopes,
        thread: contract.thread,
        status: contract.status,
        source: contract.name,
        ...options,
    });
}

const API = {
    version: generated.api_version,
    catalogHash: generated.catalog_sha256,
    root: [
        api('api_version', 'dluma.api_version() -> string', 'Returns the public DLUMA API version.'),
        api('loader_version', 'dluma.loader_version() -> string', 'Returns the running DLUMA release version.'),
        operation('core.capability.query', 'dluma.capability(id) -> capability_status|nil, error?', ['id: integer'], {
            insertText: 'capability(${1:13})',
        }),
        api('current_map', 'dluma.current_map() -> string|nil', 'Returns the active internal map name, if any.'),
        api('current_project', 'dluma.current_project() -> string|nil', 'Returns the active Workshop project name, if any.'),
        namespace('map', 'Copied Player map identity and same-generation checks.'),
        namespace('reflection', 'Read-only class, ancestry and declared field types for existing world handles.'),
        namespace('ai', 'Identity inspection for already-tracked local AI handles.'),
        api('script_scope', 'dluma.script_scope() -> "global"|"project"|"map"', 'Returns the scope declared by mod.dluma.json.'),
        operation('core.log', 'dluma.log([level], message) -> true|nil, error?', ['[level: string]', 'message: string'], {
            insertText: 'log(${1:"info"}, ${2:message})',
        }),
        namespace('xui', 'Rooted live XUI element inspection and selector helpers.'),
        api('mod', 'dluma.mod() -> mod', 'Creates this package\'s mod object. Metadata and requested access come only from mod.dluma.json.', {
            insertText: 'mod()\n$0',
        }),
    ],
    namespaces: {
        map: [
            api('current', 'dluma.map.current() -> {map, project, map_generation}|nil, error?',
                'Copies the active map identity for the current Lua owner. Retires on unload, including same-name reloads.'),
            api('is_current', 'dluma.map.is_current(snapshot_or_generation) -> boolean|nil, error?',
                'Compares an identity snapshot or numeric generation with the current Player map.',
                { parameters: ['snapshot_or_generation: table|integer'] }),
        ],
        clock: [
            operation('core.clock.monotonic_ms', 'dluma.clock.monotonic_ms() -> integer'),
        ],
        timer: [
            operation('core.timer.after', 'dluma.timer.after(seconds, callback) -> token|nil, error?', ['seconds: number', 'callback: function']),
            operation('core.timer.every', 'dluma.timer.every(seconds, callback) -> token|nil, error?', ['seconds: number', 'callback: function']),
            api('after_game', 'dluma.timer.after_game(seconds, callback) -> token|nil, error?', 'Runs once after known unpaused Player frame time on the current map. Requires game.read.', { parameters: ['seconds: number', 'callback: function'] }),
            api('every_game', 'dluma.timer.every_game(seconds, callback) -> token|nil, error?', 'Repeats on known unpaused Player frames. Does not catch up after pause or span map loads. Requires game.read.', { parameters: ['seconds: number', 'callback: function'] }),
            api('cancel', 'dluma.timer.cancel(token) -> boolean', 'Cancels an active owner-bound timer token.', { parameters: ['token: integer'] }),
        ],
        storage: [
            operation('storage.get', 'dluma.storage.get(key, [fallback]) -> scalar|nil, error?', ['key: string', '[fallback: boolean|number|string]']),
            operation('storage.set', 'dluma.storage.set(key, value) -> true|nil, error?', ['key: string', 'value: boolean|number|string']),
            operation('storage.delete', 'dluma.storage.delete(key) -> boolean|nil, error?', ['key: string']),
        ],
        configuration: [
            api('describe', 'dluma.configuration.describe(key) -> option|nil, error?',
                'Reads the effective value and approved option metadata, including the default, saved override, and type-specific bounds or choices.',
                { parameters: ['key: string'], permission: 'configuration.read', capability: 'configuration.mod' }),
            operation('configuration.get', 'dluma.configuration.get(key) -> scalar|nil, error?', ['key: string']),
        ],
        reflection: [
            operation('reflection.class_of', 'dluma.reflection.class_of(handle) -> string|nil, error?', ['handle: object']),
            operation('reflection.is_a', 'dluma.reflection.is_a(handle, class_name) -> boolean|nil, error?', ['handle: object', 'class_name: string']),
            operation('reflection.field_type', 'dluma.reflection.field_type(handle, field_name) -> string|nil, error?', ['handle: object', 'field_name: string']),
        ],
        world: [
            api('nearest_tracked_class', 'dluma.world.nearest_tracked_class(handles, origin, exact_class, radius) -> snapshot|nil, error?',
                'Filters up to 16 supplied world handles by exact runtime class before selecting the nearest within an inclusive radius. No AI census or gameplay preset lookup.',
                { parameters: ['handles: object[]', 'origin: {x,y,z}', 'exact_class: string', 'radius: number'],
                    permission: 'world.query', capability: 'world.position', thread: 'game', status: 'gated' }),
            operation('world.find', 'dluma.world.find(name, [expected_class]) -> object|nil, error?', ['name: string', '[expected_class: string]'], {
                insertText: 'find(${1:"ExactRuntimeName"}${2:, "ExpectedClass"})',
            }),
            operation('world.set_enabled_many', 'dluma.world.set_enabled_many(names, enabled, [options]) -> result|nil, error?', ['names: string[]', 'enabled: boolean', '[options: table]']),
            api('marker_position', 'dluma.world.marker_position(exact_name, [expected_class]) -> {x, y, z, map_generation}|nil, error?',
                'Copies one indexed object’s world position. Exact, case-sensitive names; duplicates are ambiguous before filtering.',
                { parameters: ['exact_name: string', '[expected_class: string]'], capability: 'world.position',
                    permission: 'world.query', thread: 'game', status: 'gated' }),
            api('list_indexed', 'dluma.world.list_indexed(class_name, [cursor], [limit]) -> page|nil, error?', 'Lists copied named entries of the exact runtime class from the current published map index (world.query). Not an ambient or alive NPC census.', { parameters: ['class_name: string', '[cursor: userdata]', '[limit: integer]'], permission: 'world.query', capability: 'world.find', thread: 'game', status: 'gated' }),
        ],
        ai: [
            api('inspect', 'dluma.ai.inspect(entity) -> {tracked, name, class_name, id, map_generation}|nil, error?',
                'Revalidates an existing AI or HumanAI world handle; does not report health, death, or gameplay preset.',
                { parameters: ['entity: object'], capability: 'world.find',
                    permission: 'world.query', thread: 'game', status: 'gated' }),
            api('nearby_indexed', 'dluma.ai.nearby_indexed(radius[, exact_class[, limit]]) -> {map_generation, items}|nil, error?',
                'Lists copied nearby named AI/HumanAI rows from the active root level index, not the ambient NPC population. Requires both world.query and player.read.',
                { parameters: ['radius: number', 'exact_class?: string', 'limit?: integer'],
                    capability: 'world.position', permission: 'world.query', thread: 'game', status: 'gated' }),
        ],
        events: [namespace('sensor', 'Sensor state and subscriptions are owner-bound and dispatched on the game thread.')],
        'events.sensor': [
            operation('events.sensor.is_inside', 'dluma.events.sensor.is_inside(name) -> boolean|nil, error?', ['name: string'], {
                insertText: 'is_inside(${1:"DLUMA_Sensor"})',
            }),
        ],
        player: [
            operation('player.local', 'dluma.player.local_player() -> player|nil, error?'),
            operation('player.vitals', 'dluma.player.vitals() -> {health, max_health, alive, map_generation}|nil, error?'),
            api('position', 'dluma.player.position() -> {x, y, z, map_generation}|nil, error?',
                'Copies the qualified local Player actor’s world-space origin. No handle, camera, or movement.',
                { permission: 'player.read', thread: 'game', status: 'gated' }),
            api('control_forward', 'dluma.player.control_forward() -> {x, y, z, map_generation}|nil, error?',
                'Copies the local Player control object’s normalized world forward vector. Not body facing, camera look, or weapon aim.',
                { permission: 'player.read', thread: 'game', status: 'gated' }),
            operation('player.variable_names', 'dluma.player.variable_names() -> string[]|nil, error?'),
            operation('player.vehicle_state', 'dluma.player.vehicle_state() -> vehicle_state|nil, error?'),
        ],
        xui: [
            api('action_status', 'dluma.xui.action_status(screen) -> status|nil, error?',
                'Returns the activation producer availability and live owner generation for an exact screen.',
                { parameters: ['screen: string'], status: 'gated' }),
            api('bind_action', 'dluma.xui.bind_action(screen, control, action, callback) -> binding|nil, error?',
                'Binds a namespaced action to an authored control for the lifetime of its screen owner.',
                { parameters: ['screen: string', 'control: string', 'action: string', 'callback: function'], status: 'gated' }),
            api('timeline', 'dluma.xui.timeline(screen, rooted_path) -> sample|nil, error?',
                'Samples playing, native tick and speed from one live XUI timeline without changing playback.',
                { parameters: ['screen: string|nil', 'rooted_path: string'], permission: 'ui.overlay',
                    capability: 'hud.visibility', thread: 'game', status: 'gated' }),
            api('inspect', 'dluma.xui.inspect(screen, rooted_path, properties) -> values|nil, error?',
                'Reads up to eight supported properties through the same exact rooted path. No short-ID fallback or atomic document snapshot.',
                { parameters: ['screen: string|nil', 'rooted_path: string', 'properties: string[]'],
                    capability: 'hud.visibility', permission: 'ui.overlay', thread: 'game', status: 'gated' }),
        ],
        ui: [
            operation('ui.subtitle.show', 'dluma.ui.send_subtitle(text, seconds, [force]) -> true|nil, error?', ['text: string', 'seconds: number', '[force: boolean]']),
            operation('ui.subtitle.update', 'dluma.ui.update_subtitle(text, [fade]) -> true|nil, error?', ['text: string', '[fade: boolean]']),
            operation('ui.quest_hud.snapshot', 'dluma.ui.quest_hud() -> hud|nil, error?'),
            operation('ui.quest_hud.override', 'dluma.ui.override_quest_hud(target_id, text) -> override|nil, error?', ['target_id: string', 'text: string']),
            operation('ui.toast', 'dluma.ui.toast(message) -> nil, error', ['message: string']),
        ],
        audio: [
            namespace('bank', 'Manifest-approved CSB banks use owner-bound opaque tokens.'),
            namespace('cue', 'CSB cue operations are bounded and owner-scoped.'),
            namespace('music', 'Exclusive stock-music ownership is process-wide and transactional.'),
            api('play_3d', 'dluma.audio.play_3d(event, position[, options]) -> true|nil, error?',
                'Submits a stock one-shot at a fixed world point. Authored bus only; volume 0..2.',
                { parameters: ['event: string', 'position: {x, y, z}', '[options: table]'],
                    capability: 'audio.positional', permission: 'audio.play', thread: 'game', status: 'gated' }),
            operation('audio.radio_dialog.play', 'dluma.audio.play_radio_dialog(speaker, group) -> true|nil, error?', ['speaker: string', 'group: string']),
            operation('audio.cue.play', 'dluma.audio.play(cue, [options]) -> sound|nil, error?', ['cue: string', '[options: table]']),
            operation('audio.cue.stop', 'dluma.audio.stop(sound, [fade_seconds]) -> true|nil, error?', ['sound', '[fade_seconds: number]']),
        ],
        'audio.bank': [
            operation('audio.bank.open', 'dluma.audio.bank.open(companion_token, bank_id) -> bank_token|nil, error?', ['companion_token: integer', 'bank_id: string']),
        ],
        'audio.cue': [
            operation('audio.cue.duration', 'dluma.audio.cue.duration(bank_token, cue) -> integer|nil, error?', ['bank_token: integer', 'cue: string']),
            operation('audio.cue.play', 'dluma.audio.cue.play(bank_token, cue, [options]) -> cue_token|nil, error?', ['bank_token: integer', 'cue: string', '[options: table]']),
            operation('audio.cue.state', 'dluma.audio.cue.state(cue_token) -> cue_state|nil, error?', ['cue_token: integer']),
            operation('audio.cue.seek', 'dluma.audio.cue.seek(cue_token, position_ms) -> true|nil, error?', ['cue_token: integer', 'position_ms: integer']),
            operation('audio.cue.set_gain', 'dluma.audio.cue.set_gain(cue_token, gain) -> true|nil, error?', ['cue_token: integer', 'gain: 0..4']),
            operation('audio.cue.set_filter', 'dluma.audio.cue.set_filter(cue_token, wet_mix, cutoff_hz) -> nil, error', ['cue_token: integer', 'wet_mix: 0..1', 'cutoff_hz: 20..18000']),
            operation('audio.cue.stop', 'dluma.audio.cue.stop(cue_token, [fade_out_ms]) -> true|nil, error?', ['cue_token: integer', '[fade_out_ms: 0..60000]']),
        ],
        'audio.music': [
            operation('audio.music.acquire', 'dluma.audio.music.acquire([fade_out_ms]) -> music_token|nil, error?', ['[fade_out_ms: 0..60000]']),
            operation('audio.music.state', 'dluma.audio.music.state(music_token) -> music_state|nil, error?', ['music_token: integer']),
            operation('audio.music.set_filter', 'dluma.audio.music.set_filter(music_token, wet_mix, cutoff_hz) -> nil, error', ['music_token: integer', 'wet_mix: 0..1', 'cutoff_hz: 20..18000']),
            operation('audio.music.release', 'dluma.audio.music.release(music_token, [resume_delay_ms]) -> true|nil, error?', ['music_token: integer', '[resume_delay_ms: 0..60000]']),
        ],
        quests: [
            operation('quests.advance_to_phase', 'dluma.quests.advance_to_phase(quest_id, phase_id) -> true|nil, error?', ['quest_id: string', 'phase_id: string'], {
                insertText: 'advance_to_phase(${1:"DLUMA_Quest"}, ${2:"DLUMA_Phase"})',
            }),
            operation('quests.start', 'dluma.quests.start(quest_id, [phase_id]) -> nil, error', ['quest_id: string', '[phase_id: string]']),
        ],
        actions: [
            operation('actions.chain.run', 'dluma.actions.run_chain(name) -> true|nil, error?', ['name: string'], {
                insertText: 'run_chain(${1:"DLUMA_ActionChain"})',
            }),
        ],
        companion: [
            operation('companion_content.open', 'dluma.companion.open(relative_path) -> artifact|nil, error?', ['relative_path: string']),
        ],
        companion_content: [
            operation('companion_content.open', 'dluma.companion_content.open(relative_path) -> companion_token|nil, error?', ['relative_path: string']),
            operation('companion_content.entry.read', 'dluma.companion_content.read_entry(companion_token, entry_path) -> string|nil, error?', ['companion_token: integer', 'entry_path: string']),
        ],
        mod: [
            api('on_load', 'mod:on_load(callback) -> token|nil, error?', 'Registers a callback when the Lua package starts.', { kind: methodKind, parameters: ['callback: function'] }),
            api('on_unload', 'mod:on_unload(callback) -> token|nil, error?', 'Registers a callback before the Lua package stops.', { kind: methodKind, parameters: ['callback: function'] }),
            api('on_map_load', 'mod:on_map_load(callback) -> token|nil, error?', 'Registers a callback when a map becomes active.', { kind: methodKind, parameters: ['callback: function'] }),
            api('on_map_unload', 'mod:on_map_unload(callback) -> token|nil, error?', 'Registers a callback before the active map exits.', { kind: methodKind, parameters: ['callback: function'] }),
            operation('events.update.subscribe', 'mod:on_update(callback) -> token|nil, error?', ['callback: function'], { kind: methodKind }),
            api('on_game_pause_changed', 'mod:on_game_pause_changed(callback) -> token|nil, error?',
                'Observes a known stock gameplay pause or resume edge in the current map. UPDATE ctx.game_paused is nil if no qualified sample exists.',
                { kind: methodKind, parameters: ['callback: function(ctx, paused)'], permission: 'game.read', thread: 'game', status: 'gated' }),
            api('on_key', 'mod:on_key(key, callback) -> token|nil, error?', 'Registers a named key callback.', { kind: methodKind, parameters: ['key: string', 'callback: function'] }),
            operation('events.sensor.enter', 'mod:on_sensor_enter(name, callback) -> token|nil, error?', ['name: string', 'callback: function'], {
                kind: methodKind,
                insertText: 'on_sensor_enter(${1:"DLUMA_Sensor"}, function(${2:ctx}, ${3:sensor})\n\t$0\nend)',
            }),
            operation('events.sensor.leave', 'mod:on_sensor_leave(name, callback) -> token|nil, error?', ['name: string', 'callback: function'], { kind: methodKind }),
            operation('events.interaction.begin', 'mod:on_interact_begin(name, callback) -> token|nil, error?', ['name: string', 'callback: function'], { kind: methodKind }),
            operation('events.enemy_killed', 'mod:on_enemy_killed(callback) -> token|nil, error?', ['callback: function'], { kind: methodKind }),
            operation('quest_phases.provider.register', 'mod:handle_quest_phase(handler_id, callback) -> token|nil, error?', ['handler_id: string', 'callback: function(ctx, phase)'], {
                kind: methodKind,
                insertText: 'handle_quest_phase(${1:"handler_id"}, function(${2:ctx}, ${3:phase})\n\t$0\nend)',
            }),
            operation('quest_phases.observer.register', 'mod:observe_quest_phase(contract_id, callback) -> token|nil, error?', ['contract_id: string', 'callback: function(ctx, phase)'], {
                kind: methodKind,
                insertText: 'observe_quest_phase(${1:"provider.mod:handler_id"}, function(${2:ctx}, ${3:phase})\n\t$0\nend)',
            }),
            api('track_phase', 'mod:track_phase(ctx, contract_id) -> trace|nil, error?',
                'Records the last delivered observation for one map and provider:handler contract, not the engine quest state.',
                { kind: methodKind, parameters: ['ctx: map callback context', 'contract_id: string'],
                    permission: 'quest.phase.observe', capability: 'quests.phase_handlers', status: 'gated' }),
            operation('configuration.changed', 'mod:on_config_changed(callback) -> token|nil, error?', ['callback: function(ctx, change)'], { kind: methodKind }),
            api('watch', 'mod:watch(predicate, options) -> token|nil, error?', 'Polls a bounded predicate and emits edge callbacks.', { kind: methodKind, parameters: ['predicate: function', 'options: table'] }),
            operation('core.token.cancel', 'mod:off(token) -> true|nil, error?', ['token: integer'], { kind: methodKind }),
        ],
        object: [
            operation('world.position', 'object:position() -> vec3|nil, error?', [], { kind: methodKind }),
            operation('world.forward_direction', 'object:forward_direction() -> vec3|nil, error?', [], { kind: methodKind }),
            operation('world.local_enabled', 'object:is_enabled() -> boolean|nil, error?', [], { kind: methodKind }),
        ],
        player_handle: [
            operation('player.position', 'player:position() -> vec3|nil, error?', [], { kind: methodKind }),
            operation('player.look_direction', 'player:look_direction() -> vec3|nil, error?', [], { kind: methodKind }),
            operation('player.body_direction', 'player:body_direction() -> vec3|nil, error?', [], { kind: methodKind }),
            operation('player.health', 'player:health() -> number|nil, error?', [], { kind: methodKind }),
            operation('player.max_health', 'player:max_health() -> number|nil, error?', [], { kind: methodKind }),
            operation('player.alive', 'player:is_alive() -> boolean|nil, error?', [], { kind: methodKind }),
            operation('player.variable_get', 'player:variable(name) -> snapshot|nil, error?', ['name: string'], { kind: methodKind }),
            operation('player.variable_set', 'player:set_variable(name, value) -> true|nil, error?', ['name: string', 'value: number'], { kind: methodKind }),
            operation('player.variable_reset', 'player:reset_variable(name) -> boolean|nil, error?', ['name: string'], { kind: methodKind }),
            api('watch_variable', 'player:watch_variable(name, callback, [options]) -> token|nil, error?', 'Watches a copied allowlisted PlayerVariables snapshot using the bounded timer service.', { kind: methodKind, parameters: ['name: string', 'callback: function', '[options: table]'], capability: 'player.read', permission: 'player.read', status: 'gated' }),
        ],
        cond: [
            api('true_', 'dluma.cond.true_() -> predicate', 'Returns a predicate that always succeeds.'),
            api('false_', 'dluma.cond.false_() -> predicate', 'Returns a predicate that always fails.'),
            api('all', 'dluma.cond.all(...predicates) -> predicate', 'Combines predicates and preserves structured errors.'),
            api('any', 'dluma.cond.any(...predicates) -> predicate', 'Combines predicates and preserves structured errors.'),
            api('not_', 'dluma.cond.not_(predicate) -> predicate', 'Negates a predicate without swallowing errors.', { parameters: ['predicate: function'] }),
            api('inside_sensor', 'dluma.cond.inside_sensor(name) -> predicate', 'Builds an exact SensorArea predicate.', { parameters: ['name: string'], capability: 'events.sensor', permission: 'events.sensor', status: 'gated' }),
            api('object_enabled', 'dluma.cond.object_enabled(name_or_object) -> predicate', 'Builds an object-enabled predicate.', { parameters: ['name_or_object'], capability: 'world.local_enable', permission: 'world.query', status: 'gated' }),
            api('player_health_below', 'dluma.cond.player_health_below(fraction) -> predicate', 'Builds a player-health predicate.', { parameters: ['fraction: 0..1'], capability: 'player.vitals', permission: 'player.read', status: 'gated' }),
            api('player_health_above', 'dluma.cond.player_health_above(fraction) -> predicate', 'Builds a player-health predicate.', { parameters: ['fraction: 0..1'], capability: 'player.vitals', permission: 'player.read', status: 'gated' }),
            api('player_health_between', 'dluma.cond.player_health_between(minimum, maximum) -> predicate', 'Builds an inclusive player-health predicate.', { parameters: ['minimum: 0..1', 'maximum: 0..1'], capability: 'player.vitals', permission: 'player.read', status: 'gated' }),
            api('storage_equals', 'dluma.cond.storage_equals(key, scalar) -> predicate', 'Builds an owner-storage equality predicate.', { parameters: ['key: string', 'scalar'] }),
            api('elapsed', 'dluma.cond.elapsed(seconds, [options]) -> predicate', 'Builds a monotonic elapsed-time predicate.', { parameters: ['seconds: number', '[options: table]'] }),
            api('distance', 'dluma.cond.distance(left, right, options) -> predicate', 'Builds a copied-position distance predicate.', { parameters: ['left', 'right', 'options: table'], capability: 'world.position', permission: 'world.query', status: 'gated' }),
        ],
        flow: [
            api('sequence', 'dluma.flow.sequence(options) -> sequence', 'Creates a bounded typed sequence.', { parameters: ['options: table'] }),
            api('wait', 'dluma.flow.wait(seconds) -> step', 'Creates a wait step.', { parameters: ['seconds: number'] }),
            api('enable', 'dluma.flow.enable(names, enabled, [options]) -> step', 'Creates a local-enable step.', { parameters: ['names: string[]', 'enabled: boolean', '[options: table]'], capability: 'world.local_enable', permission: 'world.write', status: 'gated' }),
            api('run_chain', 'dluma.flow.run_chain(name) -> step', 'Creates an authored ActionChain step.', { parameters: ['name: string'], capability: 'actions.chain', permission: 'world.write', status: 'gated' }),
            api('subtitle', 'dluma.flow.subtitle(text, duration, [force]) -> step', 'Creates a subtitle step.', { parameters: ['text: string', 'duration: number', '[force: boolean]'], capability: 'ui.subtitles', permission: 'ui.overlay', status: 'gated' }),
            api('radio_dialog', 'dluma.flow.radio_dialog(speaker, group) -> step', 'Creates a radio-dialog step.', { parameters: ['speaker: string', 'group: string'], capability: 'audio.radio_dialog', permission: 'audio.play', status: 'gated' }),
            api('storage_set', 'dluma.flow.storage_set(key, scalar) -> step', 'Creates an owner-storage step.', { parameters: ['key: string', 'scalar'], permission: 'storage.mod' }),
            api('quest_start', 'dluma.flow.quest_start(id) -> step', 'Creates a removed quest-start step; execution returns a structured removed-operation error.', { parameters: ['id: string'], capability: 'quests.native', permission: 'quest.write', status: 'removed' }),
            api('quest_advance', 'dluma.flow.quest_advance(id, phase) -> step', 'Creates a validated authored quest-transition step.', { parameters: ['id: string', 'phase: string'], capability: 'quests.native', permission: 'quest.write', status: 'gated' }),
            api('call', 'dluma.flow.call(callback) -> step', 'Creates a bounded Lua callback step.', { parameters: ['callback: function'] }),
            api('nested', 'dluma.flow.nested(sequence) -> step', 'Creates a nested sequence step.', { parameters: ['sequence'] }),
            api('random', 'dluma.flow.random(steps, [options]) -> step', 'Creates a deterministic owner-seeded random step.', { parameters: ['steps: step[]', '[options: table]'] }),
        ],
        std: [
            api('new_owned_secondary_inventory', 'dluma.std.new_owned_secondary_inventory(session, [capacity]) -> inventory|nil, error?',
                'Creates a session-local inventory for project-owned items with four reservable equipment slots and a backpack. Capacity defaults to 256 instances.',
                { parameters: ['session: string', '[capacity: integer]'] }),
            api('progress_list', 'dluma.std.progress_list() -> string[]|nil, error?',
                'Lists the named progress slots in this Workshop script storage identity. Requires storage.mod.', { permission: 'storage.mod', capability: 'storage.mod' }),
            api('progress_summaries', 'dluma.std.progress_summaries() -> {id, version, checkpoint}[]|nil, error?',
                'Reads and validates this Workshop script’s progress bank once, returning sorted slot metadata without payloads. Requires storage.mod.',
                { permission: 'storage.mod', capability: 'storage.mod' }),
            api('progress_resume_choice',
                'dluma.std.progress_resume_choice(version, ordered_checkpoints) -> {id, version, checkpoint, rank}|nil, error?',
                'Recommends the furthest compatible script-owned save using an authored checkpoint order. Read-only; does not resume or load a map.',
                { parameters: ['version: integer', 'ordered_checkpoints: string[]'],
                    permission: 'storage.mod', capability: 'storage.mod' }),
            api('progress_load', 'dluma.std.progress_load(slot) -> record|nil, error?',
                'Returns a copied progress record, or nil without an error for an absent slot. Requires storage.mod.',
                { permission: 'storage.mod', capability: 'storage.mod', parameters: ['slot: string'] }),
            api('progress_save', 'dluma.std.progress_save(slot, record) -> boolean|nil, error?',
                'Saves one author-defined versioned checkpoint record, not native quest or campaign state. Requires storage.mod.',
                { permission: 'storage.mod', capability: 'storage.mod', parameters: ['slot: string', 'record: {version, checkpoint, [data]}'] }),
            api('progress_reset', 'dluma.std.progress_reset(slot) -> boolean|nil, error?',
                'Resets just the named progress slot in this script storage identity. Requires storage.mod.',
                { permission: 'storage.mod', capability: 'storage.mod', parameters: ['slot: string'] }),
            api('once', 'dluma.std.once(callback) -> callback', 'Returns a callback that runs once.', { parameters: ['callback: function'] }),
            api('cooldown', 'dluma.std.cooldown(seconds, callback) -> callback', 'Returns a cooldown-wrapped callback.', { parameters: ['seconds: number', 'callback: function'] }),
            api('all', 'dluma.std.all(...predicates) -> predicate', 'Compatibility alias for dluma.cond.all.'),
            api('any', 'dluma.std.any(...predicates) -> predicate', 'Compatibility alias for dluma.cond.any.'),
            api('anchor_frame', 'dluma.std.anchor_frame(name_or_handle, [expected_class]) -> frame|nil, error?',
                'Captures a tracked world object as a horizontal frame. Its to_local(point) and to_world(offset) methods return copied coordinates, not a teleport.',
                { parameters: ['name_or_handle: string|object', '[expected_class: string]'],
                    capability: 'world.position', permission: 'world.query', thread: 'game', status: 'gated' }),
            api('not_', 'dluma.std.not_(predicate) -> predicate', 'Compatibility alias for dluma.cond.not_.'),
            api('player_health_below', 'dluma.std.player_health_below(fraction) -> predicate', 'Compatibility alias for dluma.cond.player_health_below.', { parameters: ['fraction: number'] }),
            api('inside_sensor', 'dluma.std.inside_sensor(name) -> predicate', 'Compatibility alias for dluma.cond.inside_sensor.', { parameters: ['name: string'] }),
            api('object_enabled', 'dluma.std.object_enabled(name) -> predicate', 'Compatibility alias for dluma.cond.object_enabled.', { parameters: ['name'] }),
            api('require_object', 'dluma.std.require_object(name, [class_name]) -> predicate', 'Builds an exact object lookup predicate.', { parameters: ['name: string', '[class_name: string]'] }),
            api('rule', 'dluma.std.rule(mod, specification) -> token|nil, error?', 'Creates a bounded polling rule.', { parameters: ['mod', 'specification: table'] }),
            api('nearest_named_marker', 'dluma.std.nearest_named_marker(names[, expected_class]) -> marker|nil, error?',
                'Selects the nearest of up to 16 named map markers to the local player in one map generation. Requires world.query and player.read.',
                { parameters: ['names: string[]', '[expected_class: string]'] }),
            api('nearest_indexed_ai', 'dluma.std.nearest_indexed_ai(radius[, exact_class]) -> hit|nil, error?',
                'Returns a verified world handle and copied distance for the nearest named indexed AI. Requires world.query and player.read; not NPC vitals.',
                { parameters: ['radius: number', 'exact_class?: string'] }),
            api('player_within_marker',
                'dluma.std.player_within_marker(name, radius, vertical_tolerance[, expected_class]) -> boolean|nil, error?',
                'Checks the X/Z radius and separate Y tolerance around an exact map marker in the current generation. Requires world.query and player.read.',
                { parameters: ['name: string', 'radius: number', 'vertical_tolerance: number', '[expected_class: string]'] }),
        ],
    },
};

API.namespaces.std.push(api('await_marker_arrival', 'dluma.std.await_marker_arrival(options) -> attempt|nil, error?',
    'Verifies one same-floor arrival from an outside baseline with a pause-aware deadline. Requires game.read, player.read and world.query. Never teleports.',
    { parameters: ['options: table'], capability: 'world.position', permission: 'world.query', thread: 'game' }));

API.namespaces.std.push(api('watch_marker_range', 'dluma.std.watch_marker_range(options) -> handle|nil, error?',
    'Watches player entry and exit around an exact marker with independent enter/exit X/Z and Y tolerances. Requires game.read, player.read and world.query.',
    { parameters: ['options: {name, enter_radius, exit_radius, enter_vertical_tolerance, exit_vertical_tolerance, [interval], [on_enter], [on_exit], [expected_class], [on_error]}'], capability: 'world.position', permission: 'world.query', thread: 'game' }));

API.namespaces.std.push(api('watch_ai_player_range', 'dluma.std.watch_ai_player_range(options) -> handle|nil, error?',
    'Samples a moving indexed AI and player with pause-aware approach/reach callbacks. Does not steer the actor or check line of sight.',
    { parameters: ['options: {entity, reach_radius, release_radius, vertical_tolerance, on_reach, [interval], [on_approach], [on_error]}'], capability: 'world.position', permission: 'world.query', access: ['game.read', 'player.read', 'world.query'], thread: 'game' }));

API.namespaces.std.push(api('watch_player_alive', 'dluma.std.watch_player_alive(options) -> handle|nil, error?',
    'Observes alive changes in consecutive valid local player samples on one map. Requires game.read and player.read.',
    { parameters: ['options: {on_change, [interval], [on_error]}'], permission: 'player.read', access: ['game.read', 'player.read'] }));
API.namespaces.std.push(api('watch_player_health_loss', 'dluma.std.watch_player_health_loss(options) -> handle|nil, error?',
    'Observes sampled net health decreases while the local player stays alive. Optional point threshold; use handle:rebaseline() after authored actor changes. Not a native damage event.',
    { parameters: ['options: {on_loss, [threshold], [interval], [on_error]}'], capability: 'player.vitals', permission: 'player.read', access: ['game.read', 'player.read'], thread: 'game' }));
API.namespaces.std.push(api('cooldown_game', 'dluma.std.cooldown_game(seconds, callback) -> handle|nil, error?',
    'Runs the first trigger immediately and drops repeats until a map game-time interval elapses. Use handle:trigger(...).',
    { parameters: ['seconds: number', 'callback: function'], permission: 'game.read' }));
API.namespaces.std.push(api('debounce_game', 'dluma.std.debounce_game(seconds, callback[, on_error]) -> handle|nil, error?',
    'Schedules the latest arguments after a quiet interval of map game time. Use handle:trigger(...) and handle:cancel().',
    { parameters: ['seconds: number', 'callback: function', '[on_error: function]'], permission: 'game.read' }));
API.namespaces.std.push(api('periodic_choice', 'dluma.std.periodic_choice(options) -> handle|nil, error?',
    'Runs a random local callback at pause-aware intervals; stops on cancellation, map exit or ordinary callback failure.',
    { parameters: ['options: {min_seconds, max_seconds, choices, [on_error]}'], capability: 'core.timers', permission: 'game.read', thread: 'game' }));

API.namespaces.std.push(api('wait_ready', 'dluma.std.wait_ready(ctx, probe, on_ready, [options]) -> request|nil, error?',
    'Retries a readiness callback until success, timeout, cancellation or a map transition. Wall-clock timing, not game-pause-aware.',
    { parameters: ['ctx: map callback context', 'probe: function', 'on_ready: function', '[options: table]'], capability: 'core.timers', thread: 'game' }));

API.methods = [...API.namespaces.mod, ...API.namespaces.object, ...API.namespaces.player_handle];

function lookupApi(label) {
    return API.root.find(entry => entry.label === label);
}

function lookupMember(namespaceName, label) {
    return (API.namespaces[namespaceName] || []).find(entry => entry.label === label);
}

function lookupMethod(label) {
    return API.methods.find(entry => entry.label === label);
}

function signatureFor(namespaceName, label) {
    if (namespaceName === 'root') return lookupApi(label);
    if (namespaceName === 'method') return lookupMethod(label);
    return lookupMember(namespaceName, label);
}

API.namespaces.std.push(api('bind_options', 'dluma.std.bind_options(keys, on_change, [on_error]) -> binding|nil, error?',
    'Reads up to 16 mod options and subscribes to actual changes of those keys in a global Lua mod.',
    { parameters: ['keys: string[]', 'on_change: function', '[on_error: function]'],
        capability: 'configuration.mod', permission: 'configuration.read', thread: 'game', status: 'implemented' }));

module.exports = { API, lookupApi, lookupMember, lookupMethod, signatureFor };
