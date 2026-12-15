#include "graphics/HomeScene.hpp"
#include "graphics/HomeStereo.hpp"
#include "graphics/Image.hpp"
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

constexpr int indexCount = (home::columns.size() - 1) * (home::rows.size() - 1) * 6;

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
    Vertex vertices[home::rows.size() * home::columns.size()];
    u16 indices[indexCount];

    explicit Mesh(const Surface& surface)
    {
        int vertex = 0;
        int next = 0;
        for (int row : home::rows) {
            for (int column : home::columns) {
                vertices[vertex] = {column * (1 + home::margin / 200) - home::margin, float(row),
                                    home::disparity(column, row), surface.u(column, row), surface.v(column, row)};
                if (column && row) {
                    int above = vertex - home::columns.size();
                    for (int index : {above - 1, above, vertex, above - 1, vertex, vertex - 1})
                        indices[next++] = index;
                }
                ++vertex;
            }
        }
    }
};

HomeScene::HomeScene()
{
    art = C2D_SpriteSheetLoad("romfs:/home.t3x");
    if (!art || C2D_SpriteSheetCount(art) != 2)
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
    mesh = new (storage) Mesh(Surface(scene.subtex));
    separateLetters(C2D_SpriteSheetGetImage(art, 1));
}

HomeScene::~HomeScene()
{
    if (mesh)
        linearFree(mesh);
    if (letters.data)
        C3D_TexDelete(&letters);
    if (shader) {
        shaderProgramFree(&program);
        DVLB_Free(shader);
    }
    if (art)
        C2D_SpriteSheetFree(art);
}

void HomeScene::separateLetters(C2D_Image logo)
{
    if (logo.subtex->width != 400 || logo.subtex->height != 240 || logo.tex->fmt != GPU_RGBA8 ||
        !C3D_TexInit(&letters, 256, 128, GPU_RGBA8))
        return;
    C3D_TexSetFilter(&letters, GPU_LINEAR, GPU_LINEAR);
    auto atlas = static_cast<u32*>(logo.tex->data);
    auto face = static_cast<u32*>(letters.data);
    Surface surface(logo.subtex);
    for (int row = 0; row < 128; ++row) {
        for (int column = 0; column < 256; ++column) {
            int left = column + 100;
            int top = row + 60;
            int textureX = surface.u(left + .5f, top + .5f) * logo.tex->width;
            int textureY = (1 - surface.v(left + .5f, top + .5f)) * logo.tex->height;
            auto& pixel = atlas[Image::offset(textureX, textureY, logo.tex->width)];
            // The white type has a bright green channel against navy and magenta.
            // Clip out the record highlights, monogram and sparkles.
            int coverage = home::letterAlpha(left, top, pixel);
            face[Image::offset(column, row, 256)] = 0xffffff00 | coverage;
            if (coverage)
                pixel = 0x0b195000 | (pixel & 255);
        }
    }
    C3D_TexFlush(logo.tex);
    C3D_TexFlush(&letters);
}

void HomeScene::draw(float eye)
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
    C2D_Prepare();

    C2D_DrawImageAt(C2D_SpriteSheetGetImage(art, 1), home::recordDepth * eye, 0, 0);
    if (letters.data) {
        static constexpr Tex3DS_SubTexture region{256, 128, 0, 1, 1, 0};
        C2D_Image face{&letters, &region};
        C2D_ImageTint edge;
        C2D_PlainImageTint(&edge, C2D_Color32(32, 48, 108, 255), 1);
        C2D_DrawImageAt(face, 100 - eye * .5f, 61, 0, &edge);
        C2D_DrawImageAt(face, 100 + home::faceDepth * eye, 60, 0);
    }
}

}
