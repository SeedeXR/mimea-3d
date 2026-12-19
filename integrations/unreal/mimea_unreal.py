"""Unreal Engine integration. Tested headlessly in UE 5.9 (Interchange and legacy FBX import):
integrations/unreal/run_unreal_test.py, results in TEST_RESULTS.md.
Run in the editor's Python console:  import mimea_unreal; mimea_unreal.import_fbx(r"C:/.../oak.fbx")
The FBX carries an FbxLODGroup, so one StaticMesh with all LODs is created ("Import Mesh LODs").
UE 5.5+ imports FBX with Interchange, which converts these FbxImportUI options; with
Interchange.FeatureFlags.Import.FBX 0 the legacy importer uses them directly.
"""
import unreal

# Unreal LOD i is drawn below screen size [i]; Mimea's LOD i is drawn down to its screen_size (0.5, 0.25, 0.1,
# billboard 0.02 = cull, which a StaticMesh cannot express). Both importers ignore the FBX LOD-group thresholds
# and auto-compute, so they are set here. Pass a preset's own values if it changes them.
SCREEN_SIZES = (1.0, 0.5, 0.25, 0.1)


def import_fbx(path, dest="/Game/Mimea", screen_sizes=SCREEN_SIZES):
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", True)
    ui.set_editor_property("import_textures", True)
    data = ui.get_editor_property("static_mesh_import_data")
    data.set_editor_property("import_mesh_lods", True)
    data.set_editor_property("combine_meshes", True)
    # Legacy importer: without these a 16 m oak arrives 16 cm tall (metres read as cm, small triangles dropped
    # as degenerate) and the vertex colours (baked AO, leaf tint) are ignored. Interchange does both by default.
    data.set_editor_property("convert_scene_unit", True)
    data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", ui)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = task.get_editor_property("imported_object_paths")
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for p in paths:
        sm = unreal.EditorAssetLibrary.load_asset(str(p))
        if isinstance(sm, unreal.StaticMesh) and screen_sizes:
            sms.set_lod_screen_sizes(sm, list(screen_sizes)[:sm.get_num_lods()])
            unreal.EditorAssetLibrary.save_loaded_asset(sm)
    unreal.log(f"mimea: imported {list(paths)}")
    return paths
