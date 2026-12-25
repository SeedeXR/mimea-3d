// FBX export through the Autodesk FBX SDK (the reference implementation of the format).
// Scene: <name> (FbxLODGroup) -> <name>_LOD<i> (FbxMesh, one material per part, ByPolygon).
// Maya, Unreal ("Import Mesh LODs") and Unity read the LOD group / _LOD<i> naming natively.
#include <algorithm>
#include <filesystem>
#include <mutex>
#include "log.h"
#include "mimea.h"

#ifdef MIMEA_WITH_FBXSDK
#include <fbxsdk.h>

namespace mimea {

bool fbx_available() { return true; }
const char* fbx_notice() {
    return "This software contains Autodesk® FBX® code developed by Autodesk, Inc. Copyright 2019 Autodesk, Inc. All rights, reserved. Such code is provided “as is” and Autodesk, Inc. disclaims any and all warranties, whether express or implied, including without limitation the implied warranties of merchantability, fitness for a particular purpose or non-infringement of third party rights. In no event shall Autodesk, Inc. be liable for any direct, indirect, incidental, special, exemplary, or consequential damages (including, but not limited to, procurement of substitute goods or services; loss of use, data, or profits; or business interruption) however caused and on any theory of liability, whether in contract, strict liability, or tort (including negligence or otherwise) arising in any way out of such code.";
}

bool write_fbx(const Model& m, const std::string& path_in, bool binary, std::string& err) {
    // Texture paths are relative to the FBX's folder. The SDK ignores SetRelativeFileName and derives each
    // texture's RelativeFilename from its FileName: a relative FileName is resolved against the process's working
    // directory (wrong whenever that is not the FBX's folder), so give it the absolute path built from the
    // FBX's fully resolved folder (macOS /var -> /private/var must match on both sides).
    std::error_code ec;
    const std::filesystem::path abs_path = std::filesystem::weakly_canonical(std::filesystem::absolute(path_in, ec), ec);
    const std::string path = abs_path.string();
    // The SDK shares global state between managers and crashes when two threads use it, even with one manager each.
    static std::mutex sdk_mutex;
    const std::lock_guard<std::mutex> lock(sdk_mutex);
    FbxManager* mgr = FbxManager::Create();
    if (!mgr) return err = "FbxManager::Create failed", false;
    struct Guard { FbxManager* m; ~Guard() { m->Destroy(); } } guard{mgr};  // frees every SDK object
    FbxIOSettings* ios = FbxIOSettings::Create(mgr, IOSROOT);
    mgr->SetIOSettings(ios);
    ios->SetBoolProp(EXP_FBX_EMBEDDED, false);

    FbxScene* scene = FbxScene::Create(mgr, m.name.c_str());
    FbxAxisSystem::MayaYUp.ConvertScene(scene);  // Y-up, right-handed (matches our geometry)
    FbxSystemUnit::m.ConvertScene(scene);         // 1 unit = 1 metre; importers rescale to cm

    const std::filesystem::path fbx_dir = abs_path.parent_path();
    auto set_paths = [&](FbxFileTexture* t, const std::string& rel) {
        const std::filesystem::path p(rel);
        t->SetFileName((p.is_absolute() ? p : (fbx_dir / p).lexically_normal()).generic_string().c_str());
    };
    std::vector<FbxSurfaceLambert*> mats;
    for (const Material& mt : m.materials) {
        FbxSurfaceLambert* l = FbxSurfaceLambert::Create(scene, mt.name.c_str());
        l->Diffuse.Set(FbxDouble3(mt.color[0], mt.color[1], mt.color[2]));
        if (!mt.texture.empty()) {
            FbxFileTexture* t = FbxFileTexture::Create(scene, (mt.name + "_tex").c_str());
            set_paths(t, mt.texture);
            t->SetMaterialUse(FbxFileTexture::eModelMaterial);
            l->Diffuse.ConnectSrcObject(t);
            if (mt.alpha_mask) l->TransparentColor.ConnectSrcObject(t);
        }
        if (!mt.normal_texture.empty()) {
            FbxFileTexture* n = FbxFileTexture::Create(scene, (mt.name + "_normal").c_str());
            set_paths(n, mt.normal_texture);
            n->SetMaterialUse(FbxFileTexture::eModelMaterial);
            l->NormalMap.ConnectSrcObject(n);
        }
        // FBX Lambert has no roughness or translucency: Mimea's importers read those from <name>.mimea.json.
        const double glow = double(std::max({mt.emissive[0], mt.emissive[1], mt.emissive[2]}));
        if (glow > 0) {
            l->Emissive.Set(FbxDouble3(mt.emissive[0] / glow, mt.emissive[1] / glow, mt.emissive[2] / glow));
            l->EmissiveFactor.Set(glow);
            if (!mt.emissive_texture.empty()) {
                FbxFileTexture* e = FbxFileTexture::Create(scene, (mt.name + "_glow").c_str());
                set_paths(e, mt.emissive_texture);
                e->SetMaterialUse(FbxFileTexture::eModelMaterial);
                l->Emissive.ConnectSrcObject(e);
            }
        }
        if (mt.height_m > 0) {
            FbxFileTexture* h = FbxFileTexture::Create(scene, (mt.name + "_height").c_str());
            set_paths(h, mt.height_texture);
            h->SetMaterialUse(FbxFileTexture::eModelMaterial);
            l->DisplacementColor.ConnectSrcObject(h);
            l->DisplacementFactor.Set(double(mt.height_m));
        }
        mats.push_back(l);
    }

    FbxNode* root = FbxNode::Create(scene, m.name.c_str());
    FbxLODGroup* group = FbxLODGroup::Create(scene, (m.name + "_lodgroup").c_str());
    group->ThresholdsUsedAsPercentage.Set(true);  // must be set before AddThreshold
    for (size_t i = 0; i + 1 < m.lods.size(); ++i) group->AddThreshold(m.lod_settings[i].screen_size * 100.0);
    root->SetNodeAttribute(group);
    scene->GetRootNode()->AddChild(root);
    {  // wind response as user properties on the root (Maya: extra attributes; integrations/WIND.md)
        const Model::Wind& w = m.wind;
        const std::pair<const char*, double> props[] = {{"mimea_medium", w.medium}, {"mimea_height", w.height}, {"mimea_sway_hz", w.sway_hz},
            {"mimea_lean_speed", w.lean_speed}, {"mimea_max_lean", w.max_lean}, {"mimea_leaf_size", w.leaf_size}, {"mimea_flutter_hz", w.flutter_hz},
            {"mimea_stem_bend", w.stem_bend}};
        for (const auto& [k, v] : props) {
            FbxProperty p = FbxProperty::Create(root, FbxDoubleDT, k);
            p.ModifyFlag(FbxPropertyFlags::eUserDefined, true);
            p.Set(v);
        }
    }

    for (size_t li = 0; li < m.lods.size(); ++li) {
        const std::string name = m.name + "_LOD" + std::to_string(li);
        size_t verts = 0;
        for (const Part& p : m.lods[li]) verts += p.vertex_count();
        FbxMesh* mesh = FbxMesh::Create(scene, (name + "_mesh").c_str());
        mesh->InitControlPoints(int(verts));
        FbxGeometryElementNormal* en = mesh->CreateElementNormal();
        en->SetMappingMode(FbxGeometryElement::eByControlPoint);
        en->SetReferenceMode(FbxGeometryElement::eDirect);
        FbxGeometryElementUV* euv = mesh->CreateElementUV("map1");
        euv->SetMappingMode(FbxGeometryElement::eByControlPoint);
        euv->SetReferenceMode(FbxGeometryElement::eDirect);
        bool has_col = false;  // vertex colours: per-leaf variation + baked AO (parts without colours get white)
        for (const Part& p : m.lods[li]) has_col |= p.col.size() == 3 * p.vertex_count() && !p.col.empty();
        FbxGeometryElementVertexColor* ecol = has_col ? mesh->CreateElementVertexColor() : nullptr;
        if (ecol) {
            ecol->SetMappingMode(FbxGeometryElement::eByControlPoint);
            ecol->SetReferenceMode(FbxGeometryElement::eDirect);
            ecol->GetDirectArray().Resize(int(verts));
        }
        FbxGeometryElementMaterial* em = mesh->CreateElementMaterial();
        em->SetMappingMode(FbxGeometryElement::eByPolygon);
        em->SetReferenceMode(FbxGeometryElement::eIndexToDirect);
        // The wind UV set goes last: CreateElement* adds to the last layer, so creating it before the colours and
        // materials put those on layer 1, and Unity 6 (layer 0 only) imported one material per LOD.
        bool has_wind = true;
        for (const Part& p : m.lods[li]) has_wind &= p.uv2.size() == 2 * p.vertex_count();
        FbxGeometryElementUV* ewind = has_wind ? mesh->CreateElementUV("mimea_wind") : nullptr;  // UV2: wind weight, phase
        bool has_flutter = has_wind;
        for (const Part& p : m.lods[li]) has_flutter &= p.uv3.size() == 2 * p.vertex_count();
        FbxGeometryElementUV* eflut = has_flutter ? mesh->CreateElementUV("mimea_flutter") : nullptr;  // UV3: flutter, leaf phase
        for (FbxGeometryElementUV* e : {ewind, eflut}) {
            if (!e) continue;
            e->SetMappingMode(FbxGeometryElement::eByControlPoint);
            e->SetReferenceMode(FbxGeometryElement::eDirect);
            e->GetDirectArray().Resize(int(verts));
        }

        FbxVector4* cp = mesh->GetControlPoints();
        en->GetDirectArray().Resize(int(verts));
        euv->GetDirectArray().Resize(int(verts));
        FbxNode* node = FbxNode::Create(scene, name.c_str());
        int base = 0;
        for (size_t pi = 0; pi < m.lods[li].size(); ++pi) {
            const Part& p = m.lods[li][pi];
            for (size_t i = 0; i < p.vertex_count(); ++i) {
                const int v = base + int(i);
                cp[v] = FbxVector4(p.pos[i].x, p.pos[i].y, p.pos[i].z);
                en->GetDirectArray().SetAt(v, FbxVector4(p.nrm[i].x, p.nrm[i].y, p.nrm[i].z));
                euv->GetDirectArray().SetAt(v, FbxVector2(p.uv[2 * i], p.uv[2 * i + 1]));
                if (ewind) ewind->GetDirectArray().SetAt(v, FbxVector2(p.uv2[2 * i], p.uv2[2 * i + 1]));
                if (eflut) eflut->GetDirectArray().SetAt(v, FbxVector2(p.uv3[2 * i], p.uv3[2 * i + 1]));
                if (ecol) {
                    const bool c = p.col.size() == 3 * p.vertex_count();
                    ecol->GetDirectArray().SetAt(v, c ? FbxColor(p.col[3 * i], p.col[3 * i + 1], p.col[3 * i + 2], 1.0) : FbxColor(1, 1, 1, 1));
                }
            }
            for (size_t t = 0; t < p.idx.size(); t += 3) {
                mesh->BeginPolygon(int(pi));  // material slot = part order on this node
                for (int k = 0; k < 3; ++k) mesh->AddPolygon(base + int(p.idx[t + size_t(k)]));
                mesh->EndPolygon();
            }
            node->AddMaterial(mats[size_t(p.material)]);
            base += int(p.vertex_count());
        }
        node->SetNodeAttribute(mesh);
        root->AddChild(node);
    }

    FbxExporter* ex = FbxExporter::Create(mgr, "");
    FbxIOPluginRegistry* reg = mgr->GetIOPluginRegistry();
    int fmt = binary ? reg->GetNativeWriterFormat() : reg->FindWriterIDByDescription("FBX ascii (*.fbx)");
    if (!ex->Initialize(path.c_str(), fmt, ios))
        return err = std::string("FBX export init failed: ") + ex->GetStatus().GetErrorString(), false;
    if (!ex->Export(scene)) return err = std::string("FBX export failed: ") + ex->GetStatus().GetErrorString(), false;
    MIMEA_LOG_INFO("wrote %s (%s FBX, %zu LODs)", path.c_str(), binary ? "binary" : "ascii", m.lods.size());
    return true;
}

}  // namespace mimea

#else  // built without the Autodesk FBX SDK

namespace mimea {
bool fbx_available() { return false; }
const char* fbx_notice() { return ""; }
bool write_fbx(const Model&, const std::string&, bool, std::string& err) {
    err = "FBX export needs the Autodesk FBX SDK: reconfigure with -DMIMEA_WITH_FBXSDK=ON -DFBXSDK_ROOT=<sdk dir>";
    return false;
}
}  // namespace mimea

#endif
