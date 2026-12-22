"""Runs inside Unreal (Tools/import.sh). Builds every asset under Content/{Props,Trees,Surfaces,People,Anims,Materials}
from raw_assets. Safe to rerun: it skips what exists unless DS_FORCE=1. DS_ONLY=props,trees,surfaces,people,anims,materials"""
import json, os, time, unreal
ROOT = os.path.abspath(unreal.SystemLibrary.get_project_directory()); RAW = ROOT + "/raw_assets"
FORCE = os.environ.get("DS_FORCE") == "1"; ONLY = [x for x in os.environ.get("DS_ONLY", "").split(",") if x]
EAL, MEL, TOOLS = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
LIST = json.load(open(ROOT + "/Tools/assets.json")); bad = []
def say(m): unreal.log_warning("DS " + m)
def fail(m): bad.append(m); say("FAILED " + m)
def want(s): return not ONLY or s in ONLY
def find(folder, cls):
    r = [unreal.load_asset(p.split(".")[0]) for p in EAL.list_assets(folder, True)] if EAL.does_directory_exist(folder) else []
    return [a for a in r if isinstance(a, cls)]

def pipeline(skeleton=None, still=False):
    p = unreal.InterchangeGenericAssetsPipeline(); m = p.get_editor_property("mesh_pipeline")
    if still: p.get_editor_property("common_meshes_properties").set_editor_property("force_all_mesh_as_type", unreal.InterchangeForceMeshType.IFMT_STATIC_MESH)
    m.set_editor_property("combine_static_meshes_behavior", unreal.InterchangeCombineStaticMeshesBehavior.ALL)
    m.set_editor_property("build_nanite", False); m.set_editor_property("create_physics_asset", True)
    if skeleton: p.get_editor_property("common_skeletal_meshes_and_animations_properties").set_editor_property("skeleton", skeleton)
    return p
def bring(src, dst, pipe):
    o = unreal.InterchangePipelineStackOverride(); o.add_pipeline(pipe)
    k = unreal.AssetImportTask(); k.filename, k.destination_path, k.automated, k.save, k.replace_existing, k.options = src, dst, True, False, True, o
    TOOLS.import_asset_tasks([k]); return list(k.imported_object_paths)

def static(kind, name, src, tris):
    if unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) is None: raise RuntimeError("mesh tools unavailable")
    dst = f"/Game/{kind}/{name}"
    if not FORCE and find(dst, unreal.StaticMesh): return
    bring(src, dst, pipeline(still=True)); ms = find(dst, unreal.StaticMesh)
    if len(ms) != 1: return fail(f"{kind} {name}: {len(ms)} meshes")
    m = ms[0]; n = m.get_num_triangles(0); sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    o = unreal.StaticMeshReductionOptions(); o.auto_compute_lod_screen_size = False; first = min(1.0, tris / max(n, 1))
    o.reduction_settings = [unreal.StaticMeshReductionSettings(first * f, s) for f, s in ((1, 1.0), (0.45, 0.22), (0.15, 0.07))]
    sub.set_lods(m, o); sub.remove_collisions(m)
    sub.add_simple_collisions(m, unreal.ScriptCollisionShapeType.BOX)
    b = m.get_bounding_box(); z = b.max - b.min
    say(f"{kind} {name}: {n} -> {m.get_num_triangles(0)} tris, {z.x:.0f}x{z.y:.0f}x{z.z:.0f} cm")
    EAL.save_directory(dst, False, True)

def texture(name, part):
    src = f"{RAW}/polyhaven/textures/{name}/{name}_{part}.jpg"; dst = "/Game/Surfaces/Textures"; path = f"{dst}/{name}_{part}"
    if EAL.does_asset_exist(path) and not FORCE: return unreal.load_asset(path)
    k = unreal.AssetImportTask(); k.filename, k.destination_path, k.automated, k.save, k.replace_existing = src, dst, True, False, True
    TOOLS.import_asset_tasks([k]); t = unreal.load_asset(path)
    if not t: fail("texture " + path); return None
    C = unreal.TextureCompressionSettings
    t.set_editor_property("srgb", part == "diff")
    t.set_editor_property("compression_settings", {"diff": C.TC_DEFAULT, "nor": C.TC_NORMALMAP, "arm": C.TC_MASKS}[part])
    EAL.save_loaded_asset(t, False); return t

P = unreal.MaterialProperty
def node(m, cls, x, y, **k):
    e = MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y)
    for a, b in k.items(): e.set_editor_property(a, b)
    return e
def link(a, out, b, inp):
    if not MEL.connect_material_expressions(a, out, b, inp): fail(f"material link {a.get_name()}.{out} -> {b.get_name()}.{inp}")
def out(a, o, prop):
    if not MEL.connect_material_property(a, o, prop): fail(f"material output {a.get_name()}.{o} -> {prop}")
def fresh(name):
    path = "/Game/Materials/" + name
    if EAL.does_asset_exist(path):
        if not FORCE: return None
        EAL.delete_asset(path)
    return TOOLS.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
def done(m): MEL.recompile_material(m); EAL.save_loaded_asset(m, False)

def materials():
    d, n, a = (texture("weathered_planks", p) for p in ("diff", "nor", "arm"))
    m = fresh("M_Surface")      # tiles by world position, so any box or terrain can wear it
    if m:
        F = "/Engine/Functions/Engine_MaterialFunctions01/Texturing/"; T = unreal.MaterialSamplerType
        size = node(m, "ScalarParameter", -1200, 400, parameter_name="Size", default_value=200.0)
        def tri(fn, pname, tex, st, y):
            t = node(m, "TextureObjectParameter", -1000, y, parameter_name=pname, texture=tex, sampler_type=st)
            f = node(m, "MaterialFunctionCall", -650, y); f.set_material_function(unreal.load_asset(F + fn))
            names = [str(x) for x in MEL.get_material_expression_input_names(f)]
            link(t, "", f, names[0]); link(size, "", f, names[1]); return f, [str(x) for x in MEL.get_material_expression_output_names(f)]
        c, co = tri("WorldAlignedTexture", "Color", d, T.SAMPLERTYPE_COLOR, 0); r, ro = tri("WorldAlignedTexture", "ARM", a, T.SAMPLERTYPE_MASKS, 300)
        w, wo = tri("WorldAlignedNormal", "Normal", n, T.SAMPLERTYPE_NORMAL, 600); say(f"surface outputs {co} {wo}")
        tint = node(m, "VectorParameter", -650, -250, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
        mul = node(m, "Multiply", -250, -50); link(c, co[-1], mul, "A"); link(tint, "", mul, "B"); out(mul, "", P.MP_BASE_COLOR)
        for ch, prop in (("r", P.MP_AMBIENT_OCCLUSION), ("g", P.MP_ROUGHNESS), ("b", P.MP_METALLIC)):
            k = node(m, "ComponentMask", -250, 250, r=ch == "r", g=ch == "g", b=ch == "b", a=False); link(r, ro[-1], k, ""); out(k, "", prop)
        out(w, wo[-1], P.MP_NORMAL); done(m)
    for name, blend, lit in (("M_Flat", unreal.BlendMode.BLEND_OPAQUE, True), ("M_Ghost", unreal.BlendMode.BLEND_TRANSLUCENT, False), ("M_Glow", unreal.BlendMode.BLEND_ADDITIVE, False)):
        m = fresh(name)
        if not m: continue
        m.set_editor_property("blend_mode", blend)
        if not lit: m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        c = node(m, "VectorParameter", -500, 0, parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1))
        if lit:
            out(c, "", P.MP_BASE_COLOR); r = node(m, "ScalarParameter", -500, 200, parameter_name="Rough", default_value=0.8); out(r, "", P.MP_ROUGHNESS)
        g = node(m, "ScalarParameter", -500, 300, parameter_name="Glow", default_value=0.0 if lit else 1.0)
        x = node(m, "Multiply", -250, 250); link(c, "", x, "A"); link(g, "", x, "B"); out(x, "", P.MP_EMISSIVE_COLOR)
        if not lit: o = node(m, "ScalarParameter", -500, 450, parameter_name="Opacity", default_value=0.4); out(o, "", P.MP_OPACITY)
        done(m)

def surfaces():
    base = unreal.load_asset("/Game/Materials/M_Surface")
    for name in LIST["textures_2k"]:
        path = "/Game/Surfaces/MI_" + name; t = [texture(name, p) for p in ("diff", "nor", "arm")]
        if (EAL.does_asset_exist(path) and not FORCE) or None in t: continue
        i = unreal.load_asset(path) or TOOLS.create_asset("MI_" + name, "/Game/Surfaces", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(i, base)
        for p, x in zip(("Color", "Normal", "ARM"), t): MEL.set_material_instance_texture_parameter_value(i, p, x)
        MEL.update_material_instance(i); EAL.save_loaded_asset(i, False)
    say(f"surfaces: {len(LIST['textures_2k'])}")

def people():
    names = [n for n in json.load(open(ROOT + "/Tools/characters.json")) if n[0] != "_"]; names.sort(key=lambda n: n != "sam"); sk = None
    for n in names:
        dst = "/Game/People/" + n
        if FORCE or not find(dst, unreal.SkeletalMesh): bring(f"{RAW}/characters/{n}.glb", dst, pipeline(sk))
        ms = find(dst, unreal.SkeletalMesh)
        if len(ms) != 1: fail(f"person {n}: {len(ms)} meshes"); continue
        sk = sk or ms[0].get_editor_property("skeleton"); own = ms[0].get_editor_property("skeleton")
        if own != sk: fail(f"person {n}: own skeleton {own.get_path_name()}")
        b = ms[0].get_bounds(); say(f"person {n}: {b.box_extent.z * 2:.0f} cm, {len(ms[0].materials)} materials"); EAL.save_directory(dst, False, True)

ANIMS = """Unarmed/MM_Idle Unarmed/Walk/MF_Unarmed_Walk_Fwd Unarmed/Walk/MF_Unarmed_Walk_Bwd Unarmed/Walk/MF_Unarmed_Walk_Left Unarmed/Walk/MF_Unarmed_Walk_Right
Unarmed/Jog/MF_Unarmed_Jog_Fwd Unarmed/Jog/MF_Unarmed_Jog_Bwd Unarmed/Jog/MF_Unarmed_Jog_Left Unarmed/Jog/MF_Unarmed_Jog_Right Unarmed/Jump/MM_Dash
Unarmed/Attack/MM_Attack_01 Unarmed/Attack/MM_Attack_02 Unarmed/Attack/MM_Attack_03 Unarmed/Attack/MM_ChargedAttack
Pistol/MF_Pistol_Idle_ADS Pistol/MM_Pistol_Fire Pistol/MM_Pistol_Reload Pistol/Jog/MF_Pistol_Jog_Fwd Pistol/Jog/MF_Pistol_Jog_Bwd Pistol/Jog/MF_Pistol_Jog_Left Pistol/Jog/MF_Pistol_Jog_Right
Rifle/MF_Rifle_Idle_ADS Rifle/MM_Rifle_Fire Rifle/MM_Rifle_Reload Rifle/Jog/MF_Rifle_Jog_Fwd Rifle/Jog/MF_Rifle_Jog_Bwd Rifle/Jog/MF_Rifle_Jog_Left Rifle/Jog/MF_Rifle_Jog_Right
Rifle/HitReact/MM_HitReact_Front_Lgt_01 Rifle/HitReact/MM_HitReact_Front_Med_01 Rifle/HitReact/MM_HitReact_Front_Hvy_01 Rifle/HitReact/MM_HitReact_Back_Med_01
Death/MM_Death_Back_01 Death/MM_Death_Front_01 Death/MM_Death_Front_02 Death/MM_Death_Front_03 Death/MM_Death_Left_01 Death/MM_Death_Right_01""".split()
def anims():
    M = "/Game/Characters/Mannequins/"; src = unreal.load_asset(M + "Meshes/SKM_Manny_Simple"); dst = (find("/Game/People/sam", unreal.SkeletalMesh) or [None])[0]
    if not src or not dst: return fail(f"animations: source {src}, target {dst}")
    if not FORCE and len(find("/Game/Anims", unreal.AnimSequence)) >= len(ANIMS): return
    R = "/Game/People/Rig"
    for n in ("IK_Manny", "IK_Person", "RTG_Person"):
        if EAL.does_asset_exist(f"{R}/{n}"): EAL.delete_asset(f"{R}/{n}")
    a = TOOLS.create_asset("IK_Manny", R, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory()); b = TOOLS.create_asset("IK_Person", R, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    r = TOOLS.create_asset("RTG_Person", R, unreal.IKRetargeter, unreal.IKRetargetFactory())
    unreal.IKRetargetBatchOperation.auto_generate_retarget_assets(src, dst, a, b, r); EAL.save_directory(R, False, True)
    i = unreal.IKRetargetBatchOperationInputs(); reg = unreal.AssetRegistryHelpers.get_asset_registry()
    q = [EAL.find_asset_data(M + "Anims/" + x) for x in ANIMS]
    for x, d in zip(ANIMS, q):
        if not d.is_valid(): fail("missing animation " + x)
    i.assets_to_retarget = [d for d in q if d.is_valid()]; i.source_mesh, i.target_mesh, i.ik_retarget_asset = src, dst, r
    i.target_path = "/Game/Anims"; i.include_referenced_assets = False; i.overwrite_existing_files = True
    unreal.IKRetargetBatchOperation.run_batch_retarget(i); EAL.save_directory("/Game/Anims", False, True)
    got = find("/Game/Anims", unreal.AnimSequence); say(f"animations: {len(got)} of {len(ANIMS)}")
    if len(got) < len(ANIMS): fail("some animations were not retargeted")

t0 = time.time(); unreal.load_module("StaticMeshEditor")   # not loaded by itself without a window
def step(name, fn):
    if want(name):
        s = time.time()
        try: fn()
        except Exception as e: import traceback; fail(f"{name}: {e} {traceback.format_exc()[-500:]}")
        say(f"STEP {name} {time.time() - s:.0f}s")
def props():
    for n in LIST["models_1k"]:
        try: static("Props", n, f"{RAW}/polyhaven/{n}/{n}.gltf", 16000)
        except Exception as e: fail(f"prop {n}: {e}")
def trees():
    for n in LIST["trees_1k"]:
        f = f"{RAW}/polyhaven/{n}/{n}_thin.gltf"; static("Trees", n, f if os.path.exists(f) else f.replace("_thin", ""), 110000)
for nm, fn in (("materials", materials), ("surfaces", surfaces), ("props", props), ("trees", trees), ("people", people), ("anims", anims)): step(nm, fn)
say(f"DONE {time.time() - t0:.0f}s, {len(bad)} problems"); [say("PROBLEM " + b[:400]) for b in bad]
