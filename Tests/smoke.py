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

# Repeated previews must reuse the two additive batches and release all local lights.
def light_batches():
    return [x for x in manager.get_components_by_class(u.InstancedStaticMeshComponent)
            if x.get_material(0) and x.get_material(0).get_name() in ('M_LampDistant','M_RoadFalloff')]
for _ in range(2):
    manager.preview_night()
    assert manager.get_night_factor()==1
    assert sorted(c.get_instance_count() for c in light_batches())==[poles.get_instance_count(),3*poles.get_instance_count()]
    manager.preview_day()
    assert manager.get_active_light_count()==0
    assert all(not c.is_visible() for c in light_batches())
u.log('DISTANT LIGHT TEST PASS')

# Three independent defaults and a per-spline absolute override.
c=spawn(u.RoadSpawnerPath,-8000,20000,0,0)
c.set_editor_property("lanes",u.RoadWidth.SINGLE)
opts.set_editor_property("enabled",True)
a.set_editor_property("street_lights",opts)
a.bake_current_level()
def scales():
    return {round(poles.get_instance_transform(i,True).scale3d.x,2) for i in range(poles.get_instance_count())}
assert scales()=={0.8,1.,1.2},scales()
for key,value in zip(("single","two","four"),(.65,.95,1.5)):
    manager.set_editor_property(key+"_lane_lamp_scale",value)
manager.rebuild_street_lights()
assert scales()=={.65,.95,1.5},scales()
opts.set_editor_property("scale",1.1)
a.set_editor_property("street_lights",opts)
a.bake_current_level()
assert scales()=={.65,.95,1.1},scales()
opts.set_editor_property("scale",0.)
a.set_editor_property("street_lights",opts)
a.bake_current_level()
assert scales()=={.65,.95,1.5},scales()
u.log("SCALE TEST PASS")

# Reuse the preview pool while switching cone settings and scaled ground masks.
editor.select_nothing()
world.set_level_viewport_camera_info(u.Vector(0,0,1000),u.Rotator(0,-60,0))
for inner,outer,radius,width,length,softness in [(20.,48.,20.,9.,17.,.3),(35.,65.,23.,14.,26.,.75)]:
    for key,val in zip(("inner_cone_angle","outer_cone_angle","attenuation_radius","ground_light_width","ground_light_length","ground_light_softness"),(inner,outer,radius,width,length,softness)):
        manager.set_editor_property(key,val)
    manager.preview_night()
    spots=[c for c in manager.get_components_by_class(u.SpotLightComponent) if c.is_visible()]
    assert 0<len(spots)<=32
    for spot in spots:
        assert spot.get_editor_property("inner_cone_angle")==inner
        assert spot.get_editor_property("outer_cone_angle")==outer
        assert spot.get_editor_property("attenuation_radius")==radius*100
    ground,=[c for c in light_batches() if c.get_material(0).get_name()=="M_RoadFalloff"]
    for i in range(poles.get_instance_count()):
        k=poles.get_instance_transform(i,True).scale3d.x
        mask=ground.get_instance_transform(i,True).scale3d
        assert abs(mask.x-width*k)<.001 and abs(mask.y-length*k)<.001
    manager.preview_day()
u.log("LIGHT DISTRIBUTION PASS")
