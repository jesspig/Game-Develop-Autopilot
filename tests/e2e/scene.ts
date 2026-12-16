import assert from 'node:assert/strict';
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, renameSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { generateGdextension } from '../../devtools/lib/gdextension';

const [godot, task = 'T-05'] = process.argv.slice(2);
assert(godot, 'bun tests/e2e/scene.ts <godot> [T-05|T-06|T-07|T-08]');
assert(['T-05','T-06','T-07','T-08'].includes(task), 'unknown task');
const build = resolve('build/debug');
const evidence = resolve('.handoff/evidence', task);
mkdirSync(evidence, { recursive: true });
const run = mkdtempSync(join(evidence, 'run-'));
console.log(run);
const project = join(run, 'fixture');
const addon = join(project, 'addons/game-develop-autopilot');

const lib = 'game-develop-autopilot.dll';

const env = { ...process.env, GDA_FORCE_HEADLESS: '1', GDA_HOME: join(run, 'home'), APPDATA: join(run, 'app'), LOCALAPPDATA: join(run, 'local') };
for (const dir of [project, env.APPDATA, env.LOCALAPPDATA, env.GDA_HOME]) mkdirSync(dir);
const put = (name: string, content: string) => writeFileSync(join(project, name), content);
const read = (name: string) => readFileSync(join(project, name), 'utf8');
put('project.godot', `config_version=5
[application]
config/name="SceneRegression"
run/main_scene="res://Main.tscn"
[rendering]
renderer/rendering_method="gl_compatibility"
`);
put('Nested.tscn', `[gd_scene format=3]
[node name="Nested" type="Node"]
[node name="Internal" type="Node" parent="."]
`);
put('Main.tscn', `[gd_scene format=3]
[ext_resource type="Script" path="res://probe.gd" id="1"]
[ext_resource type="PackedScene" path="res://Nested.tscn" id="2"]
[node name="Main" type="Node2D"]
script = ExtResource("1")
[node name="A" type="Node2D" parent="."]
position = Vector2(10, 20)
[node name="B" type="Node" parent="A"]
[node name="Nested" parent="A" instance=ExtResource("2")]
[node name="C" type="Node2D" parent="."]
position = Vector2(4, 6)
[node name="UndoMe" type="Node" parent="."]
[node name="Keep" type="Node" parent="UndoMe"]
${task === 'T-07' ? `[node name="Old" type="Node2D" parent="."]
[node name="Leaf" type="Node2D" parent="Old"]
position = Vector2(42, 8)
[node name="Nested" parent="Old" instance=ExtResource("2")]
[connection signal="visibility_changed" from="Old/Leaf" to="Old" method="hide"]
` : ''}
`);
copyFileSync(join(project, 'Main.tscn'), join(run, 'original.tscn'));
put('probe.gd', `@tool
extends Node2D
class FailedBackupLoader extends ResourceFormatLoader:
    func _get_recognized_extensions():
        return PackedStringArray(['tscn'])
    func _handles_type(type):
        return type == 'PackedScene'
    func _recognize_path(path, _type):
        return path.contains('gda_replace_backups')
    func _load(_path, _original_path, _use_sub_threads, _cache_mode):
        return PackedScene.new()
var loader = FailedBackupLoader.new()
var last = ''
var events = []
var actions = 0
func _ready():
    if Engine.is_editor_hint() or '${task}' != 'T-08':
        return
    var target = Button.new()
    target.name = 'Target'
    target.position = Vector2(50, 40)
    target.size = Vector2(100, 80)
    add_child(target)
    FileAccess.open('res://events.json', FileAccess.WRITE).store_string('[]')
func _input(event):
    if Engine.is_editor_hint() or not event is InputEventMouseButton:
        return
    if event.double_click and event.pressed:
        actions += 1
    events.append([event.button_index,event.position.x,event.position.y,event.pressed,event.double_click,actions])
    FileAccess.open('res://events.json', FileAccess.WRITE).store_string(JSON.stringify(events))
func _process(_delta):
    if not Engine.is_editor_hint() or EditorInterface.get_edited_scene_root() != self or not FileAccess.file_exists('res://command.txt'):
        return
    var command = FileAccess.get_file_as_string('res://command.txt')
    DirAccess.remove_absolute('res://command.txt')
    if command == last or command.is_empty():
        return
    last = command
    match command:
        'control':
            $UndoMe.free()

        'lose':
            $A/B.owner = null
            var unknown = Node.new()
            unknown.name = 'Unknown'
            add_child(unknown)
    if command == 'badLoad':
        ResourceLoader.add_resource_format_loader(loader, true)
    if command == 'goodLoad':
        ResourceLoader.remove_resource_format_loader(loader)
    if command == 'block':
        FileAccess.open('user://gda_replace_backups', FileAccess.WRITE).store_string('block')
    if command == 'unblock':
        DirAccess.remove_absolute('user://gda_replace_backups')
    if command == 'outside':
        $Old/Leaf.item_rect_changed.connect($C.hide, CONNECT_PERSIST)
    if command == 'disconnect':
        $Old/Leaf.item_rect_changed.disconnect($C.hide)
    var performed = false
    if command.begins_with('undo') or command.begins_with('redo'):
        var manager = EditorInterface.get_editor_undo_redo()
        var history = manager.get_history_undo_redo(manager.get_object_history_id(self))
        performed = history.undo() if command.begins_with('undo') else history.redo()
    var nodes = {}
    for child in find_children('*', '', true, false):
        nodes[str(get_path_to(child))] = [str(get_path_to(child.owner)) if child.owner else null, child.get_index()]
    if command.begins_with('restore'):
        var path = FileAccess.get_file_as_string('res://backup.txt')
        var packed = ResourceLoader.load(path, 'PackedScene', ResourceLoader.CACHE_MODE_IGNORE)
        var old = packed.instantiate()
        var leaf = old.get_node_or_null('Leaf')
        nodes.backup = [old.name,old.get_class()]
        if leaf and old.has_node('Nested/Internal'):
            nodes.backup.append_array([leaf.name, leaf.position.x, leaf.visibility_changed.is_connected(old.hide), old.get_node('Nested/Internal').owner.name])
        old.free()
    if '${task}' == 'T-06':
        nodes.performed = performed
        var a = get_node('A') if has_node('A') else get_node('C/A')
        nodes.world = [a.global_position.x, a.global_position.y]
    var output = 'res://' + command + '.json'
    var file = FileAccess.open(output + '.tmp', FileAccess.WRITE)
    file.store_string(JSON.stringify(nodes))
    file.close()
    DirAccess.rename_absolute(output + '.tmp', output)
`);
async function probe(command: string) {
  put('command.tmp', command);
  renameSync(join(project,'command.tmp'), join(project,'command.txt'));
  for (let i = 0; i < 1800; i++) {
    if (existsSync(join(project, command + '.json'))) return JSON.parse(read(command + '.json'));
    await Bun.sleep(50);
  }
  throw Error('probe timeout ' + command);
}
let serial = 0;
function call(tool: string, args = {}, failure?:RegExp, confirmed = true) {
  const cmd = [join(build, 'gda.exe'), 'call', '--process', tool, '--args', JSON.stringify(args), ...(confirmed ? ['--confirm'] : []), '--backend', 'godot', '--project', project, '--call-wait'];
  const r = Bun.spawnSync(cmd, { env, timeout: 15000 });
  const text = r.stdout.toString();
  writeFileSync(join(run, `${++serial}-${tool}.log`), JSON.stringify({cmd, code:r.exitCode}) + '\n' + text + r.stderr);
  if (failure) {
    assert.notEqual(r.exitCode, 0, text);
    assert.match(text, failure);
    return;
  }
  assert.equal(r.exitCode, 0, text);
  const data = JSON.parse(text).data;
  const result = data.result ?? data;
  return JSON.parse(result.payload);
}
async function editor(label: string, test: () => Promise<void>) {
  const proc = Bun.spawn([godot, '--headless', '--editor', '--verbose', '--path', project, '--log-file', join(run, label + '.log'), 'res://Main.tscn'], { env, stdout:Bun.file(join(run, label+'.out')), stderr:Bun.file(join(run, label+'.err')) });
  try {
    await Promise.race([probe(label), proc.exited.then(code => {throw Error('editor exit '+code)})]);
    await test();
  } finally {
    if (proc.exitCode === null) proc.kill();
    await proc.exited;
  }
}
const imp = Bun.spawnSync([godot, '--headless', '--import', '--path', project, '--log-file', join(run, 'import.log')], { env, timeout: 60000 });
console.log('import', imp.exitCode);
assert.equal(imp.exitCode, 0, 'fixture import failed');
generateGdextension(addon);
copyFileSync(join(build, lib), join(addon, lib));
console.log('sha256', new Bun.CryptoHasher('sha256').update(readFileSync(join(addon, lib))).digest('hex'));
put('.godot/extension_list.cfg', 'res://addons/game-develop-autopilot/game-develop-autopilot.gdextension\n');
if (task === 'T-05') {
  await editor('before', async () => {
    assert.deepEqual(JSON.parse(read('before.json'))['A/B'], ['.', 0]);
    call('create_scene_node', {mode:'scene', path:'res://Nested.tscn', name:'Temporary', owner:false});
    call('create_scene_node', {mode:'bundle', type:'Node', parent_path:'Main', name:'Scratch', owner:false});
    const nodes = await probe('control');
    assert.deepEqual(nodes.Temporary, [null, 2]);
    assert.deepEqual(nodes.Scratch, [null, 3]);
    const save = () => call('save_editor_scene', {include_paths:true, include_hash:true});
    const control = save();
    assert.equal(control.nodes_match, true, JSON.stringify(control));
    assert.deepEqual(control.inherited_paths, ['Main/A/Nested/Internal']);
    const lost = await probe('lose');
    assert.equal(lost['A/B'][0], null);
    const receipt = save();
    const verify = call('get_scene_tree', {verify:true}).result.verify;
    assert.doesNotMatch(read('Main.tscn'), /name="(B|Temporary|Unknown|UndoMe)"/);
    for (const result of [receipt, verify]) {
      assert.equal(result.nodes_match ?? result.match, false, JSON.stringify(result));
      assert.deepEqual(result.missing_paths.sort(), ['Main/A/B', 'Main/Unknown']);
      assert.deepEqual(result.inherited_paths, ['Main/A/Nested/Internal']);
    }
  });
  await editor('reload', async () => {
    const nodes = JSON.parse(read('reload.json'));
    assert.deepEqual(Object.keys(nodes).sort(), ['A','A/Nested','A/Nested/Internal','C']);
    assert.equal(call('save_editor_scene').nodes_match, true);
  });
} else if (task === 'T-06') {
  const snapshot = (name: string) => JSON.parse(read(name+'.json'));
  const check = (state: any, moved: boolean) => {
    const a = moved ? 'C/A' : 'A';
    assert.deepEqual(state[a], ['.', 0]);
    assert.deepEqual(state[a+'/B'], ['.', 0]);
    assert.deepEqual(state[a+'/Nested'], ['.', 1]);
    assert.deepEqual(state[a+'/Nested/Internal'], [a+'/Nested', 0]);
    assert.deepEqual(state.world, [10,20]);
    assert.deepEqual(state['UndoMe/Keep'], ['.', 0]);
    assert.deepEqual(state.UndoMe, ['.', moved ? 1 : 2]);
  };
  const save = (label:string) => {
    const receipt = call('save_editor_scene', {include_paths:true});
    copyFileSync(join(project, 'Main.tscn'), join(run, label+'.tscn'));
    assert.equal(receipt.nodes_match, true, JSON.stringify(receipt));
  };
  await editor('before', async () => {
    check(snapshot('before'), false);
    call('edit_scene_node', {action:'reparent', path:'A', new_parent_path:'C', keep_world_position:true, confirm:true});
    check(await probe('moved'), true);
    save('moved');
    const restored = await probe('undoMove');
    assert.equal(restored.performed, true);
    check(restored, false);
    save('restored');
    const again = await probe('redoMove');
    assert.equal(again.performed, true);
    check(again, true);
    save('again');
    call('delete_scene_node', {path:'UndoMe', confirm:true});
    assert(!('UndoMe' in await probe('deleted')));
    const kept = await probe('undoDelete');
    assert.equal(kept.performed, true);
    check(kept, true);
    save('kept');
  });
  await editor('reload', async () => check(snapshot('reload'), true));
  copyFileSync(join(run, 'restored.tscn'), join(project, 'Main.tscn'));
  await editor('reloadUndo', async () => check(snapshot('reloadUndo'), false));
} else if (task === 'T-07') {
  const args = {action:'replace', path:'Old', replacement_path:'C'};
  const replace = () => call('edit_scene_node', {...args, confirm:true}).result;
  const paths:string[] = [];
  for (const label of ['before','restart','second']) {
    await editor(label, async () => {
      const original = JSON.parse(read(label+'.json'));
      assert.deepEqual(original['Old/Leaf'], ['.',0]);
      if (label === 'before') {
        call('edit_scene_node', {...args, confirm:false}, /confirm/i, false);
        assert.deepEqual(await probe('afterDenied'), original);
        await probe('block');
        call('edit_scene_node', {...args, confirm:true}, /failed to (prepare|save) replacement backup/);
        assert.deepEqual(await probe('unblock'), original);
        await probe('badLoad');
        call('edit_scene_node', {...args,confirm:true}, /backup could not be reloaded/);
        assert.deepEqual(await probe('goodLoad'), original);
        await probe('outside');
        call('edit_scene_node', {...args, confirm:true}, /backup.*(connection|mismatch|verify)/i);
        assert.deepEqual(await probe('disconnect'), original);
      }
      const result = replace();
      assert.equal(result.destructive, true);
      assert(!paths.includes(result.backup_path), 'backup overwritten');
      paths.push(result.backup_path);
      put('backup.txt', result.backup_path);
      const restored = await probe('restore'+label);
      assert(!('Old/Leaf' in restored));
      assert.deepEqual(restored.backup, ['Old','Node2D','Leaf',42,true,'Nested']);
    });
  }
} else if (task === 'T-08') {
  await editor('before', async () => {
    call('editor_session', {action:'play_main', confirm:true});
    try {
      for (let i=0; i<400 && !existsSync(join(project,'events.json')); i++) await Bun.sleep(50);
      const events = () => JSON.parse(read('events.json'));
      assert.deepEqual(events(), []);
      const expected = [];
      let actions = 0;
      for (const mode of ['queue','sequence','ui']) {
        for (const gesture of ['single','repeat','double']) {
          const double = gesture === 'double';
          const click = {button_index:1, position:{x:100,y:80}, click:true, double_click:double};
          const count = gesture === 'repeat' ? 2 : 1;
          for (let i=0; i<count; ++i) {
            if (mode === 'queue') call('game_input', {action:mode,type:'mouse_button',...click,confirm:true});
            if (mode === 'sequence') call('game_input', {action:mode,inputs:[{kind:'mouse_button',at_frame:1,...click}],confirm:true});
            if (mode === 'ui') call('click_game_ui_element', {path:'Target',button_index:1,double_click:double,confirm:true});
            await Bun.sleep(350);
            expected.push([1,100,80,true,false,actions],[1,100,80,false,false,actions]);
            if (double) {
              actions++;
              expected.push([1,100,80,true,true,actions],[1,100,80,false,false,actions]);
            }
          }
          copyFileSync(join(project,'events.json'), join(run,mode+'-'+gesture+'.json'));
        }
      }
      assert.deepEqual(events(),expected);
    } finally {
      call('editor_scene_control',{action:'stop',confirm:true});
    }
  });
}
console.log(task, 'passed');
