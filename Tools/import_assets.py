"""Runs inside Unreal (Tools/import.sh). Builds every asset under Content/{Props,Trees,Surfaces,People,Anims,Materials}
from raw_assets. Safe to rerun: it skips what exists unless DS_FORCE=1. DS_ONLY=props,trees,surfaces,people,anims,materials"""
import json, os, time, unreal
ROOT = os.path.abspath(unreal.SystemLibrary.get_project_directory()); RAW = ROOT + "/raw_assets"
FORCE = os.environ.get("DS_FORCE") == "1"; ONLY = [x for x in os.environ.get("DS_ONLY", "").split(",") if x]; AGAIN = os.environ.get("DS_AGAIN", "").split(",")          # DS_AGAIN=fern_02,... brings just those in afresh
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
    if name in AGAIN:
        for d in (dst, "/Game/Looks/" + name):
            if EAL.does_directory_exist(d): EAL.delete_directory(d)
    if not FORCE and find(dst, unreal.StaticMesh): return
    bring(src, dst, pipeline(still=True)); ms = find(dst, unreal.StaticMesh)
    if len(ms) != 1: return fail(f"{kind} {name}: {len(ms)} meshes")
    m = ms[0]; n = m.get_num_triangles(0); sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    o = unreal.StaticMeshReductionOptions(); o.auto_compute_lod_screen_size = False; first = min(1.0, tris / max(n, 1))
    o.reduction_settings = [unreal.StaticMeshReductionSettings(first * f, s) for f, s in (((1, 1.0),) if n < 200 else ((1, 1.0), (0.45, 0.22), (0.15, 0.07)))]          # cards are as simple as they get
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
        m = unreal.load_asset(path); MEL.delete_all_material_expressions(m); return m      # rebuilt in place, so its instances keep their parent
    return TOOLS.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
def done(m): MEL.recompile_material(m); EAL.save_loaded_asset(m, False)

U = unreal.MaterialUsage
def usable(m, *uses):
    for u in uses: MEL.set_base_material_usage(m, u, True)
def weather():       # shared by every material: how much snow lies on things that face up
    path = "/Game/Materials/MPC_World"
    if EAL.does_asset_exist(path): return unreal.load_asset(path)
    c = TOOLS.create_asset("MPC_World", "/Game/Materials", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    k = unreal.CollectionScalarParameter(); k.set_editor_property("parameter_name", "Snow"); k.set_editor_property("default_value", 0.0)
    c.set_editor_property("scalar_parameters", [k]); EAL.save_loaded_asset(c, False); return c
def scalar(m, name, v, x, y): return node(m, "ScalarParameter", x, y, parameter_name=name, default_value=v)
def op(m, cls, a, b, x, y, ao="", bo=""): n = node(m, cls, x, y); link(a, ao, n, "A"); link(b, bo, n, "B"); return n
def mix(m, a, b, t, x, y, ao="", bo="", to=""): n = op(m, "LinearInterpolate", a, b, x, y, ao, bo); link(t, to, n, "Alpha"); return n
def snowy(m, base, bo=""):
    up = node(m, "ComponentMask", 0, 900, r=False, g=False, b=True, a=False); link(node(m, "VertexNormalWS", -200, 900), "", up, "")
    top = node(m, "Saturate", 300, 900); link(op(m, "Multiply", op(m, "Subtract", up, node(m, "Constant", 0, 1000, r=0.45), 150, 900), node(m, "Constant", 150, 1000, r=3.0), 220, 900), "", top, "")
    s = node(m, "CollectionParameter", 0, 1100, collection=weather(), parameter_name="Snow")
    k = op(m, "Multiply", op(m, "Multiply", top, s, 400, 950), scalar(m, "TakesSnow", 1.0, 300, 1100), 500, 950)
    return mix(m, base, node(m, "Constant3Vector", 300, 700, constant=unreal.LinearColor(0.72, 0.76, 0.82, 1)), k, 600, 500, bo)
def cutout(m, alpha=None):       # masked twin with a dithered Fade, for leaves, hair and whatever stands in front of the player
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED); m.set_editor_property("two_sided", True)
    f = node(m, "MaterialFunctionCall", 300, 1300); f.set_material_function(unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    link(scalar(m, "Fade", 1.0, 100, 1300), "", f, str(MEL.get_material_expression_input_names(f)[0])); o = str(MEL.get_material_expression_output_names(f)[0])
    if alpha: x = op(m, "Multiply", f, alpha, 500, 1300, o); out(x, "", P.MP_OPACITY_MASK)
    else: out(f, o, P.MP_OPACITY_MASK)

def surface_material(name, cut):      # tiles by world position, so any box or terrain can wear it
    m = fresh(name)
    if not m: return
    d, n, a = (texture("weathered_planks", p) for p in ("diff", "nor", "arm"))
    F = "/Engine/Functions/Engine_MaterialFunctions01/Texturing/"; T = unreal.MaterialSamplerType
    size = scalar(m, "Size", 200.0, -1200, 400)
    def tri(fn, pname, tex, st, y):
        t = node(m, "TextureObjectParameter", -1000, y, parameter_name=pname, texture=tex, sampler_type=st)
        f = node(m, "MaterialFunctionCall", -650, y); f.set_material_function(unreal.load_asset(F + fn))
        names = [str(x) for x in MEL.get_material_expression_input_names(f)]
        link(t, "", f, names[0]); link(size, "", f, names[1]); return f, [str(x) for x in MEL.get_material_expression_output_names(f)]
    c, co = tri("WorldAlignedTexture", "Color", d, T.SAMPLERTYPE_COLOR, 0); r, ro = tri("WorldAlignedTexture", "ARM", a, T.SAMPLERTYPE_MASKS, 300)
    w, wo = tri("WorldAlignedNormal", "Normal", n, T.SAMPLERTYPE_NORMAL, 600)
    tint = node(m, "VectorParameter", -650, -250, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    out(snowy(m, op(m, "Multiply", c, tint, -250, -50, co[-1])), "", P.MP_BASE_COLOR)
    for ch, prop in (("r", P.MP_AMBIENT_OCCLUSION), ("g", P.MP_ROUGHNESS), ("b", P.MP_METALLIC)):
        k = node(m, "ComponentMask", -250, 250, r=ch == "r", g=ch == "g", b=ch == "b", a=False); link(r, ro[-1], k, ""); out(k, "", prop)
    out(w, wo[-1], P.MP_NORMAL)
    if cut: cutout(m)
    usable(m, U.MATUSAGE_INSTANCED_STATIC_MESHES); done(m)

def model_material(name, cut, leaf=False):        # every imported model wears an instance of this
    m = fresh(name)
    if not m: return
    T = unreal.MaterialSamplerType
    def tex(pname, t, st, y): return node(m, "TextureSampleParameter2D", -900, y, parameter_name=pname, texture=t, sampler_type=st)
    c = tex("Color", texture("weathered_planks", "diff"), T.SAMPLERTYPE_COLOR, 0); r = tex("RM", texture("weathered_planks", "arm"), T.SAMPLERTYPE_MASKS, 300)
    n = tex("Normal", unreal.load_asset("/Engine/EngineMaterials/DefaultNormal"), T.SAMPLERTYPE_NORMAL, 600)
    tint = node(m, "VectorParameter", -900, -250, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1)); base = snowy(m, op(m, "Multiply", c, tint, -500, 0, "RGB"))
    out(base, "", P.MP_BASE_COLOR); out(n, "RGB", P.MP_NORMAL); use = scalar(m, "UseRM", 0.0, -900, 500)
    out(mix(m, scalar(m, "Rough", 0.85, -700, 400), r, use, -400, 300, "", "G"), "", P.MP_ROUGHNESS)
    out(op(m, "Multiply", r, scalar(m, "Metal", 0.0, -700, 550), -400, 500, "B"), "", P.MP_METALLIC)
    glow = op(m, "Multiply", c, scalar(m, "Glow", 0.0, -700, 800), -400, 750, "RGB"); hit = op(m, "Multiply", node(m, "Constant3Vector", -700, 900, constant=unreal.LinearColor(0.9, 0.12, 0.06, 1)), scalar(m, "Flash", 0.0, -700, 1000), -400, 900)
    out(op(m, "Add", glow, hit, -200, 800), "", P.MP_EMISSIVE_COLOR)
    if leaf: m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE); out(op(m, "Multiply", base, scalar(m, "Through", 0.9, -300, 1050), 0, 1050), "", P.MP_SUBSURFACE_COLOR)      # light passes through leaves
    if cut: cutout(m, mix(m, node(m, "Constant", -400, 1300, r=1.0), c, scalar(m, "UseAlpha", 0.0, -600, 1400), -200, 1300, "", "A"))
    usable(m, U.MATUSAGE_INSTANCED_STATIC_MESHES, U.MATUSAGE_SKELETAL_MESH); done(m)

def materials():
    weather()
    for n, c in (("M_Surface", False), ("M_SurfaceCut", True)): surface_material(n, c)
    for n, c in (("M_Model", False), ("M_ModelCut", True)): model_material(n, c)
    model_material("M_ModelLeaf", True, True)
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
def looks():         # imported models each bring their own full material: give them light instances of the two shared ones instead
    solid, cut = (unreal.load_asset("/Game/Materials/" + n) for n in ("M_Model", "M_ModelCut")); leaf = unreal.load_asset("/Game/Materials/M_ModelLeaf"); made = kept = 0; left = []; leaves = 0
    for root, cls, prop in (("/Game/Props", unreal.StaticMesh, "static_materials"), ("/Game/Trees", unreal.StaticMesh, "static_materials"), ("/Game/People", unreal.SkeletalMesh, "materials")):
        for mesh in find(root, cls):
            group = mesh.get_path_name().split("/")[3]; slots = list(mesh.get_editor_property(prop)); changed = False
            for at, s in enumerate(slots):
                old = s.get_editor_property("material_interface")
                if not isinstance(old, unreal.Material): continue
                t = {}
                for x in MEL.get_used_textures(old):
                    k = x.get_name().lower()
                    if x.get_path_name().startswith("/Game"): t["Normal" if "nor_gl" in k or "norm" in k else "RM" if any(w in k for w in ("rough", "metal", "_arm")) else "Color"] = x
                blend = old.get_editor_property("blend_mode"); leafy = group.startswith(("tuft_", "bush_", "weeds", "leafy")); masked = blend == unreal.BlendMode.BLEND_MASKED or leafy
                if "Color" not in t or (blend == unreal.BlendMode.BLEND_TRANSLUCENT and not leafy): kept += 1; continue
                name = "MI_" + old.get_name(); folder = "/Game/Looks/" + group; path = f"{folder}/{name}"
                i = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
                MEL.set_material_instance_parent(i, cut if masked else solid)
                for k, x in t.items(): MEL.set_material_instance_texture_parameter_value(i, k, x)
                n = old.get_name(); rm = t["RM"].get_name().lower() if "RM" in t else ""
                v = {"UseRM": float(bool(rm)), "Metal": float("metal" in rm or "_arm" in rm), "UseAlpha": float(masked), "Rough": 0.25 if "eye" in n and "brow" not in n else 0.62 if n == "skin" else 0.88, "TakesSnow": float("People" not in root)}
                for k, x in v.items():
                    if k != "UseAlpha" or masked: MEL.set_material_instance_scalar_parameter_value(i, k, x)
                MEL.update_material_instance(i); EAL.save_loaded_asset(i, False); s.set_editor_property("material_interface", i); slots[at] = s; changed = True; made += 1          # a slot is a copy: put it back
            if changed: mesh.modify(); mesh.set_editor_property(prop, slots); EAL.save_loaded_asset(mesh, False)
    BRIGHT = {"tuft_": (1.5, 1.25, 0.85), "bush_": (1.9, 1.75, 1.45), "weeds": (1.2, 1.0, 0.8), "leafy": (0.95, 0.8, 0.6)}       # autumn-dry and light enough to read from above
    for p in EAL.list_assets("/Game/Looks", True):
        i = unreal.load_asset(p.split(".")[0]); g = p.split("/")[3]
        if g in ("weeds", "leafy", "fern_02", "shrub_03", "shrub_sorrel_01", "weed_plant_02") or g.startswith(("tuft_", "bush_")) or (EAL.does_directory_exist("/Game/Trees/" + g) and i.get_editor_property("parent").get_name() != "M_Model"):
            if i.get_editor_property("parent").get_name() != "M_ModelLeaf": MEL.set_material_instance_parent(i, leaf)
            c = MEL.get_material_instance_texture_parameter_value(i, "Color")
            if c and MEL.get_material_instance_scalar_parameter_value(i, "UseAlpha") > 0 and not c.get_editor_property("do_scale_mips_for_alpha_coverage"):          # thin leaves stay as full far off as they are close to
                c.set_editor_property("do_scale_mips_for_alpha_coverage", True); c.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0, 0, 0, 0.33)); EAL.save_loaded_asset(c, False)
            t = next((v for k, v in BRIGHT.items() if g.startswith(k)), (1.25, 1.15, 0.95)); MEL.set_material_instance_vector_parameter_value(i, "Tint", unreal.LinearColor(*t, 1)); MEL.update_material_instance(i); EAL.save_loaded_asset(i, False); leaves += 1
    say(f"{leaves} leaf materials")
    for root, cls, prop in (("/Game/Props", unreal.StaticMesh, "static_materials"), ("/Game/People", unreal.SkeletalMesh, "materials")):
        for mesh in find(root, cls):
            for s in mesh.get_editor_property(prop):
                if isinstance(s.get_editor_property("material_interface"), unreal.Material): left.append(f"{mesh.get_name()}/{s.get_editor_property('material_interface').get_name()}")
    say("still their own: " + ", ".join(left)); say(f"looks: {made} instances made, {kept} own materials kept")

def step(name, fn):
    if want(name):
        s = time.time()
        try: fn()
        except Exception as e: import traceback; fail(f"{name}: {e} {traceback.format_exc()[-500:]}")
        say(f"STEP {name} {time.time() - s:.0f}s")
def props():
    for n in LIST["models_1k"]:
        if n in TUFTS.values() and n not in ("shrub_03", "weed_plant_02"): continue          # only used in clumps
        try: static("Props", n, f"{RAW}/polyhaven/{n}/{n}.gltf", 16000)
        except Exception as e: fail(f"prop {n}: {e}")
TUFTS = {"tuft_tall": "grass_medium_01", "tuft_mid": "grass_medium_01", "tuft_low": "grass_medium_01", "bush_dry": "wild_rooibos_bush", "bush_big": "wild_rooibos_bush", "weeds": "weed_plant_02", "leafy": "shrub_03"}
def tufts():
    for n, src in TUFTS.items(): static("Props", n, f"{RAW}/polyhaven/{src}/{n}.gltf", 22000)
def audio():
    import glob
    for f in sorted(glob.glob(f"{RAW}/audio/*.wav") + glob.glob(f"{RAW}/voice/V_*.wav")):
        n = os.path.basename(f)[:-4]; to = "/Game/Voice" if n.startswith("V_") else "/Game/Audio"; path = to + "/" + n
        if EAL.does_asset_exist(path) and not FORCE: continue
        k = unreal.AssetImportTask(); k.filename, k.destination_path, k.automated, k.save, k.replace_existing = f, to, True, False, True
        TOOLS.import_asset_tasks([k]); w = unreal.load_asset(path)
        if not w: fail("sound " + n); continue
        w.set_editor_property("looping", n.startswith("music_") or n in ("wind", "night", "rain")); EAL.save_loaded_asset(w, False)
    say(f"{len(find('/Game/Audio', unreal.SoundWave))} sounds, {len(find('/Game/Voice', unreal.SoundWave))} spoken lines")
def trees():
    for n in LIST["trees_1k"]:
        f = f"{RAW}/polyhaven/{n}/{n}_thin.gltf"; static("Trees", n, f if os.path.exists(f) else f.replace("_thin", ""), 110000)
for nm, fn in (("materials", materials), ("surfaces", surfaces), ("props", props), ("tufts", tufts), ("audio", audio), ("trees", trees), ("people", people), ("anims", anims), ("looks", looks)): step(nm, fn)
say(f"DONE {time.time() - t0:.0f}s, {len(bad)} problems"); [say("PROBLEM " + b[:400]) for b in bad]
