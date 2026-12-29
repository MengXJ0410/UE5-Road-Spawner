"""Run only in a disposable blank project with Python Editor Script Plugin enabled."""
import unreal as u

editor = u.get_editor_subsystem(u.EditorActorSubsystem)
world = u.get_editor_subsystem(u.UnrealEditorSubsystem)
level = u.get_editor_subsystem(u.LevelEditorSubsystem)
assert not editor.get_all_level_actors() or world.get_editor_world().get_name() == 'Entry'
def spawn(cls,x,y,z,yaw=0):
    return editor.spawn_actor_from_class(cls,u.Vector(x,y,z),u.Rotator(0,0,yaw))

a = spawn(u.RoadSpawnerPath,-8000,0,0)
a.set_editor_property('lanes',u.RoadWidth.FOUR)
b = spawn(u.RoadSpawnerPath,0,-8000,0,90)
a.bake_current_level()
def meshes():
    return [o for o in editor.get_all_level_actors() if o.actor_has_tag('RoadSpawner.Baked.v1')]
assert len(meshes()) == 3
b.set_actor_rotation(u.Rotator(0,0,77),False)
a.bake_current_level()
assert len(meshes()) == 3
for o in meshes():
    c=o.static_mesh_component
    u.log('RS TEST '+str((o.get_actor_label(),c.static_mesh.get_num_triangles(0),c.get_collision_profile_name())))
    assert c.static_mesh.get_num_triangles(0)>30
    if o.get_actor_label()=='Road Spawner Asphalt':
        assert c.get_collision_enabled()!=u.CollisionEnabled.NO_COLLISION
    else:
        assert c.get_collision_enabled()==u.CollisionEnabled.NO_COLLISION
h=u.SystemLibrary.line_trace_single(world.get_editor_world(),u.Vector(0,0,500),u.Vector(0,0,-500),u.TraceTypeQuery.TRACE_TYPE_QUERY1,True,[],u.DrawDebugTrace.NONE,True)
assert h and 'Asphalt' in h.to_tuple()[9].get_actor_label()
u.log('RS TEST PASS')
manager,=[o for o in editor.get_all_level_actors() if isinstance(o,u.RoadSpawnerManager)]
poles=manager.get_editor_property("poles")
count=poles.get_instance_count()
assert count>0
manager.rebuild_street_lights()
assert poles.get_instance_count()==count
manager.set_editor_property("enable_street_lights",False)
manager.rebuild_street_lights()
assert not poles.get_instance_count()
manager.set_editor_property("enable_street_lights",True)
manager.set_editor_property("four_lane_spacing",15.)
manager.rebuild_street_lights()
assert poles.get_instance_count()>count
opts=a.get_editor_property("street_lights")
opts.set_editor_property("enabled",False)
a.set_editor_property("street_lights",opts)
a.bake_current_level()
assert 0<poles.get_instance_count()<count
u.log("LAMP TEST PASS")
