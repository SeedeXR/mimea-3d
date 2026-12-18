"""Unreal Engine integration (UNTESTED in Unreal - see todo.md).
Run in the editor's Python console:  import mimea_unreal; mimea_unreal.import_fbx(r"C:/.../oak.fbx")
The FBX carries an FbxLODGroup, so one StaticMesh with all LODs is created ("Import Mesh LODs").
Note: on engines where Interchange handles FBX (UE 5.5+), FbxImportUI options may be ignored;
Interchange also reads FBX LOD groups.
"""
import unreal


def import_fbx(path, dest="/Game/Mimea"):
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", True)
    ui.set_editor_property("import_textures", True)
    data = ui.get_editor_property("static_mesh_import_data")
    data.set_editor_property("import_mesh_lods", True)
    data.set_editor_property("combine_meshes", True)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", ui)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = task.get_editor_property("imported_object_paths")
    unreal.log(f"mimea: imported {list(paths)}")
    return paths
