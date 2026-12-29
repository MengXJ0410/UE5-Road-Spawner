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

# Four lanes along +X, angled two-lane crossing, separate single-lane guide.
def rail_count(key):
    return manager.get_editor_property(key).get_instance_count()

def wave_sides():
    batch=manager.get_editor_property("wave_posts")
    return {round(batch.get_instance_transform(i,True).translation.y) for i in range(batch.get_instance_count())}

assert wave_sides()=={-850,850}
tube_count=rail_count("tube_rails")
both_count=rail_count("wave_rails")
assert tube_count and both_count and rail_count("wave_terminals")>=4
# The two-lane spline is rotated, so measure signed distances in its local space.
def tube_sides():
    batch=manager.get_editor_property("tube_posts")
    origin=b.get_actor_location()
    right=b.get_actor_right_vector()
    return {round((batch.get_instance_transform(i,True).translation-origin).dot(right))
            for i in range(batch.get_instance_count())}

for two,four in [(-150,20),(-150,250),(250,-150),(0,0),(20,20)]:
    manager.set_editor_property("two_lane_guardrail_inset",float(two))
    manager.set_editor_property("four_lane_guardrail_inset",float(four))
    manager.rebuild_guardrails()
    assert wave_sides()=={four-870,870-four},wave_sides()
    assert tube_sides()=={two-500,500-two},tube_sides()
u.log("GUARDRAIL INSET PASS")
# Imported crossing data must survive reconstruction after editing the manager.
manager.set_editor_property("imported_walks",[u.Vector(50000,0,400),u.Vector(50000,100,400)])
for extra in (True,False):
    manager.set_editor_property("two_lane_fourth_rail",extra)
    manager.rebuild_guardrails()
    assert len(manager.get_editor_property("imported_walks"))==2
    assert rail_count("tube_rails")==tube_count and rail_count("wave_rails")==both_count
    for key,top in [("tube_rails",92.1 if extra else 74.1),("tube_posts",98 if extra else 80),
                    ("wave_rails",106),("wave_posts",106),("wave_terminals",107.6)]:
        mesh=manager.get_editor_property(key).static_mesh
        bounds=mesh.get_bounding_box()
        assert mesh.get_num_lods()==3 and abs(bounds.max.z-top)<0.1, key
        if key=="wave_rails":
            assert abs(bounds.min.z-44)<0.1
        if key.endswith("_rails"):
            boxes=mesh.get_editor_property("body_setup").get_editor_property("agg_geom").get_editor_property("box_elems")
            assert len(boxes)==1 and boxes[0].get_editor_property("center").z+boxes[0].get_editor_property("z")/2>=top-0.1
for mode,expected in [(u.GuardrailSide.LEFT,{-850}),(u.GuardrailSide.RIGHT,{850}),(u.GuardrailSide.OFF,set()),(u.GuardrailSide.BOTH,{-850,850})]:
    manager.set_editor_property("four_lane_guardrails",mode)
    manager.rebuild_guardrails()
    assert wave_sides()==expected
    assert rail_count("tube_rails")==tube_count
assert rail_count("wave_rails")==both_count
a.set_editor_property("guardrail_side",u.GuardrailSide.LEFT)
a.bake_current_level()
assert wave_sides()=={-850}
manager.set_editor_property("enable_guardrails",False)
manager.rebuild_guardrails()
assert not any(rail_count(k) for k in ("wave_posts","wave_rails","wave_terminals","tube_posts","tube_rails"))
assert poles.get_instance_count()>0
u.log("GUARDRAIL TEST PASS")
