import unreal as u,time
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
mgr,=[a for a in ed.get_all_level_actors() if isinstance(a,u.RoadSpawnerManager)]
n=0
u.EditorPythonScripting.set_keep_python_script_alive(True)
def tick(dt):
 global n,start
 n+=1
 if n in (35,65,95):ed.select_nothing()
 if n in (50,80,110):
  u.log('SEL start '+str(n))
  start=time.perf_counter()
  ed.set_selected_level_actors([mgr])
  u.log('SEL returned %.4f'%(time.perf_counter()-start))
 if n in (51,52,53,81,82,83,111,112,113):
  u.log('SEL frame %d %.4f selected=%s'%(n,time.perf_counter()-start,mgr in ed.get_selected_level_actors()))
 if n==125:
  ed.select_nothing()
  u.unregister_slate_post_tick_callback(cb)
  u.EditorPythonScripting.set_keep_python_script_alive(False)
cb=u.register_slate_post_tick_callback(tick)
