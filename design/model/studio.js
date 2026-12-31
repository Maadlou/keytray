const options=JSON.parse(fs.read('parts/job.json'));
const paths=JSON.parse(fs.read('cameras.json'));
const scene=C.scene;
if(options.import)bpy.ops.import_scene.gltf({filepath:fs.stat('creator-micro'+options.variant+'.glb').path});
scene.unit_settings.system='METRIC';scene.unit_settings.scale_length=.01;
scene.frame_start=0;scene.frame_set(0);
const pad=D.objects.get('pad');
scene.render.engine='CYCLES';scene.cycles.samples=24;scene.cycles.use_denoising=true;scene.cycles.max_bounces=4;
scene.render.threads_mode='FIXED';scene.render.threads=5;
scene.view_settings.view_transform='Standard';scene.render.image_settings.file_format='PNG';
scene.world=D.worlds.new('Cyclorama');scene.world.use_nodes=true;
const bg=scene.world.node_tree.nodes.get('Background');bg.inputs.get('Color').default_value=[.98,.98,1,1];bg.inputs.get('Strength').default_value=.62;
function area(name,loc,size,power,colour){
  const light=D.lights.new(name,'AREA');light.energy=power;light.shape='DISK';light.size=size;light.color=colour;
  const obj=D.objects.new(name,light);scene.collection.objects.link(obj);obj.location=loc;
  obj.rotation_euler=[Math.atan2(Math.hypot(loc[0],loc[1]),loc[2]),0,Math.atan2(loc[0],-loc[1])];return obj;
}
area('Softbox · left',[-23,2,15],14,3100,[1,.98,.97]);
area('Softbox · rim',[11,16,7],11,520,[.95,.975,1]);
area('Bounce · front',[8,-18,9],18,545,[1,.99,.99]);
area('Canopy',[8,-5,27],21,6930,[1,1,1]).visible_glossy=false;
area('Fill · switches',[-6,-27,4],22,810,[1,1,1]).visible_glossy=false;
area('Return · underside',[9,-8,-17],19,2280,[1,.99,.98]);
const mesh=D.meshes.new('Sweep');mesh.from_pydata([[-400,-400,0],[400,-400,0],[400,400,0],[-400,400,0]],[],[[0,1,2,3]]);
const floor=D.objects.new('Sweep',mesh);scene.collection.objects.link(floor);floor.location=[0,0,-1.91];
const paint=D.materials.new('Paper');paint.use_nodes=true;paint.node_tree.nodes.get('Principled BSDF').inputs.get('Base Color').default_value=[.48,.48,.48,1];
paint.node_tree.nodes.get('Principled BSDF').inputs.get('Roughness').default_value=.91;mesh.materials.append(paint);
for(const [name,spec] of Object.entries(paths)){
  const camera=D.cameras.new(name);camera.clip_end=3000;camera.clip_start=.5;camera.sensor_fit='HORIZONTAL';
  if(spec.ortho){camera.type='ORTHO';camera.ortho_scale=spec.ortho;}else camera.lens=spec.lens;
  camera.shift_x=spec.shift[0];camera.shift_y=spec.shift[1];
  const obj=D.objects.new(name,camera);scene.collection.objects.link(obj);obj.parent=pad;
  obj.matrix_basis=[...[0,1,2].map(index=>[...spec.rotation.map(row=>row[index]),0]),[...spec.location,1]];
}
const cable=D.objects.get('cable');
function choose(name){
  const spec=paths[name];scene.camera=D.objects.get(name);
  scene.render.resolution_x=spec.width;scene.render.resolution_y=spec.height;
  floor.hide_render=name==='underside';cable.hide_render=!['beauty','plug'].includes(name);
  C.view_layer.update();
}
const results=[];
for(const name of options.views){
  choose(name);
  const result=await ba.render.frame({engine:'CYCLES',device:'CPU',samples:options.samples,percentage:options.percent,path:fs.stat('parts').path+'/'+name+options.variant+'.png',attach:'none'});
  results.push([name,result.width,result.height,result.render_ms]);
}
if(options.save){
  choose('beauty');
  for(const image of Array.from(D.images))if(image.source==='FILE'&&!image.packed_file)image.pack();
  await ba.session.save({path:fs.stat('parts').path+'/final.blend',compress:true});
}
return results;
