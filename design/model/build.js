const spec=JSON.parse(fs.read('parts/index.json'));
for(const obj of Array.from(D.objects)) D.objects.remove(obj,{do_unlink:true});
for(const group of [D.meshes,D.materials,D.images]) for(const item of Array.from(group)) if(!item.users)group.remove(item);
const scene=C.scene;
scene.unit_settings.system='METRIC';scene.unit_settings.scale_length=.01;
const pad=D.objects.new('pad',null);scene.collection.objects.link(pad);
pad.rotation_euler=[spec.tilt,0,0];pad.empty_display_size=.2;
const materials={};
for(const [name,[rgb,rough,metal,image]] of Object.entries(spec.palette)){
  const mat=D.materials.new(name);mat.use_nodes=true;
  mat.diffuse_color=[...rgb,1];mat.roughness=rough;mat.metallic=metal;
  const graph=mat.node_tree,shader=graph.nodes.get('Principled BSDF');
  shader.inputs.get('Base Color').default_value=[...rgb,1];
  shader.inputs.get('Roughness').default_value=rough;shader.inputs.get('Metallic').default_value=metal;
  if(image){
    const tex=graph.nodes.new('ShaderNodeTexImage');tex.location=[-620,320];tex.image=D.images.load(fs.stat(image).path);tex.image.pack();
    graph.links.new(tex.outputs.get('Color'),shader.inputs.get('Base Color'));
  }
  materials[name]=mat;
}
const meshes={};
for(const {name,file,loc} of spec.objects){
  let mesh=meshes[file];
  if(!mesh){
    const data=JSON.parse(fs.read(`parts/${file}.json`));
    mesh=D.meshes.new(file);mesh.from_pydata(data.vertices,[],data.faces);mesh.update();
    for(const mat of data.materials)mesh.materials.append(materials[mat]);
    mesh.polygons.foreach_set('material_index',new Int32Array(data.slots));mesh.shade_smooth();
    const layer=mesh.uv_layers.new({name:'UVMap'});
    layer.uv.foreach_set('vector',new Float32Array(data.uv.flat()));
    mesh.normals_split_custom_set(data.normals);mesh.update();meshes[file]=mesh;
  }else if(name.startsWith('cap-')){
    mesh=mesh.copy();mesh.name=name;mesh.materials[0]=materials[name];
  }
  const node=D.objects.new(name,mesh);scene.collection.objects.link(node);node.location=loc;node.parent=pad;
}
C.view_layer.update();
const output=fs.stat('parts').path;
const result=await ba.export.glb({path:output+'/base.glb',objects:['pad',...spec.objects.map(item=>item.name)]});
await ba.session.save({path:output+'/assembly.blend',compress:true});
return {bytes:result.bytes,triangles:result.triangles,vertices:result.vertices};
