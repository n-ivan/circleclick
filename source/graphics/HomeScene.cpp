#include "graphics/HomeScene.hpp"
#include "graphics/HomeStereo.hpp"
#include <new>

extern "C" {
extern u32 home_shbin[];
extern const u32 home_shbin_size;
}

namespace practice {
namespace {
struct Vertex {
    float column, row, disparity;
    float u, v;
};

constexpr int columns = 20, rows = 12;
constexpr int indexCount = columns * rows * 6 * home::layers.size();

struct Surface {
    float originU, originV, acrossU, acrossV, downU, downV;

    explicit Surface(const Tex3DS_SubTexture* region)
    {
        Tex3DS_SubTextureTopLeft(region, &originU, &originV);
        Tex3DS_SubTextureTopRight(region, &acrossU, &acrossV);
        Tex3DS_SubTextureBottomLeft(region, &downU, &downV);
        acrossU = (acrossU - originU) / region->width;
        acrossV = (acrossV - originV) / region->width;
        downU = (downU - originU) / region->height;
        downV = (downV - originV) / region->height;
    }

    float u(float column, float row) const { return originU + column * acrossU + row * downU; }
    float v(float column, float row) const { return originV + column * acrossV + row * downV; }
};
}

struct HomeScene::Mesh {
    Vertex vertices[(rows + 1) * (columns + 1) * home::layers.size()];
    u16 indices[indexCount];

    explicit Mesh(C2D_SpriteSheet art)
    {
        int vertex = 0, next = 0;
        for (unsigned i = 0; i < home::layers.size(); ++i) {
            Surface surface(C2D_SpriteSheetGetImage(art, i).subtex);
            const auto& plate = home::layers[i];
            for (int row = 0; row <= rows; ++row) {
                for (int column = 0; column <= columns; ++column) {
                    float u = float(column) / columns, v = float(row) / rows;
                    float x = u * plate.width, y = v * plate.height;
                    vertices[vertex] = {plate.left + x, plate.top + y,
                                        home::disparity(static_cast<home::Layer>(i), u, v),
                                        surface.u(x, y), surface.v(x, y)};
                    if (column && row) {
                        int above = vertex - columns - 1;
                        for (int index : {above - 1, above, vertex, above - 1, vertex, vertex - 1})
                            indices[next++] = index;
                    }
                    ++vertex;
                }
            }
        }
    }
};

HomeScene::HomeScene()
{
    art = C2D_SpriteSheetLoad("romfs:/home.t3x");
    if (!art || C2D_SpriteSheetCount(art) != 6)
        return;
    shader = DVLB_ParseFile(home_shbin, home_shbin_size);
    if (!shader)
        return;
    shaderProgramInit(&program);
    if (R_FAILED(shaderProgramSetVsh(&program, &shader->DVLE[0])))
        return;
    projectionLocation = shaderInstanceGetUniformLocation(program.vertexShader, "projection");
    eyeLocation = shaderInstanceGetUniformLocation(program.vertexShader, "eye");
    auto scene = C2D_SpriteSheetGetImage(art, 0);
    C3D_TexSetFilter(scene.tex, GPU_LINEAR, GPU_LINEAR);
    void* storage = linearAlloc(sizeof(Mesh));
    if (!storage)
        return;
    mesh = new (storage) Mesh(art);
    GSPGPU_FlushDataCache(mesh, sizeof(Mesh));
}

HomeScene::~HomeScene()
{
    if (mesh)
        linearFree(mesh);
    if (shader) {
        shaderProgramFree(&program);
        DVLB_Free(shader);
    }
    if (art)
        C2D_SpriteSheetFree(art);
}

void HomeScene::drawLogo() const
{
    C2D_DrawImageAt(C2D_SpriteSheetGetImage(art, 5), 41, 85, 0);
    C2D_DrawImageAt(C2D_SpriteSheetGetImage(art, home::Wordmark), 135, 100, 0);
}

void HomeScene::draw(float eye, bool showLogo)
{
    C2D_Flush();
    C3D_BindProgram(&program);
    C3D_Mtx projection;
    Mtx_OrthoTilt(&projection, 0, 400, 240, 0, -1, 1, true);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, projectionLocation, &projection);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, eyeLocation, eye, 0, 0, 0);
    auto attributes = C3D_GetAttrInfo();
    AttrInfo_Init(attributes);
    AttrInfo_AddLoader(attributes, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attributes, 1, GPU_FLOAT, 2);
    auto buffers = C3D_GetBufInfo();
    BufInfo_Init(buffers);
    BufInfo_Add(buffers, mesh->vertices, sizeof(Vertex), 2, 0x10);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_TexBind(0, C2D_SpriteSheetGetImage(art, 0).tex);
    for (int stage = 0; stage < 6; ++stage)
        C3D_TexEnvInit(C3D_GetTexEnv(stage));
    C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Both, GPU_TEXTURE0, GPU_TEXTURE0, GPU_TEXTURE0);
    C3D_DrawElements(GPU_TRIANGLES, indexCount, C3D_UNSIGNED_SHORT, mesh->indices);
    if (showLogo && record.ready())
        record.draw();
    C2D_Prepare();
    if (!showLogo)
        return;

    if (!record.ready())
        C2D_DrawImageAt(C2D_SpriteSheetGetImage(art, 5), 55, 39, 0);
    auto face = C2D_SpriteSheetGetImage(art, home::Wordmark);
    C2D_ImageTint edge;
    C2D_PlainImageTint(&edge, C2D_Color32(8, 13, 51, 255), 1);
    C2D_DrawImageAt(face, 149, 59, 0, &edge);
    C2D_DrawImageAt(face, 149 + home::faceDepth * eye, 57, 0);
}

}
