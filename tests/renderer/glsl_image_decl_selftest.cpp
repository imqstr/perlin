// FindImageDeclarations must find exactly what the whole-text regex finds. Synthetic cases always run; given a
// directory (a shader pack checked out for local testing), every file under it is compared too.
#include "client/systems/javashaders/GlslTokens.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::jshader::glsl;

namespace {
    bool Same(const std::vector<ImageDecl>& a, const std::vector<ImageDecl>& b) {
        if (a.size() != b.size())
            return false;
        for (size_t i = 0; i < a.size(); i++)
            if (a[i].layoutFirst != b[i].layoutFirst || a[i].type != b[i].type || a[i].name != b[i].name)
                return false;
        return true;
    }

    size_t Compare(const std::string& text, const std::string& what) {
        const auto slow = FindImageDeclarationsSlow(text);
        EXPECT_TRUE(Same(FindImageDeclarations(text), slow)) << what;
        return slow.size();
    }
}

TEST(GlslImageDecl, MatchesTheWholeTextSearch) {
    const char* cases[] = {
        "layout(rgba8) uniform image2D colorimg0;",
        "void main(){}\nlayout (r32ui) uniform uimage3D voxel_img;\n",
        "layout(binding = 2, rgba16f) writeonly uniform image2D a; layout(rgba8) readonly uniform image3D b;",
        "uniform sampler2D tex; // image2D in a comment without a declaration\n",
        "layout(rgba8)\n  restrict\n  uniform\n  iimage2DArray  arr ;",
        "coherent volatile uniform image2D plain;",
        "struct S { int image2Dx; };",
        "layout(rgba8) uniform image2D unterminated",
        "image2D",
        "imageStore(img, ivec2(0), vec4(1)); imageLoad(x, ivec2(0));",
        "}layout(r32f) uniform image3D afterBrace;{layout(r32f) uniform image3D afterOpen;",
        "uniform image2D a; uniform image2D b; uniform image3D c;",
    };
    size_t found = 0;
    for (const char* c : cases)
        found += Compare(c, c);
    EXPECT_GE(found, 11);
}

TEST(GlslImageDecl, ShaderPack) {
    const char* folder = std::getenv("PERLIN_TEST_SHADERS");
    if (!folder)
        GTEST_SKIP() << "set PERLIN_TEST_SHADERS to a folder of shader packs";
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        const std::string ext = entry.path().extension().string();
        if (!entry.is_regular_file() || (ext != ".glsl" && ext != ".fsh" && ext != ".vsh" && ext != ".csh" &&
                                         ext != ".gsh" && ext != ".inc"))
            continue;
        std::ifstream in(entry.path(), std::ios::binary);
        std::stringstream source;
        source << in.rdbuf();
        Compare(source.str(), entry.path().string());
    }
}
