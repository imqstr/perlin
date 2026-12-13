// Content ingestion test for the JSON UI engine.
//
// Builds the immutable content snapshot from a resource directory laid out the way
// a Bedrock pack is: `ui/_ui_defs.json` plus screens, a `texts/en_US.lang` and a
// `font/font_metadata.json`. It checks that the reader keeps layers in priority
// order, that a later layer overrides an earlier one, that language entries merge
// with the later file winning, and that a malformed document is reported instead
// of aborting the snapshot.
//
// Only the engine and the host content reader are linked: no GPU, no pack stack.

#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine_host/EngineHost.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
    namespace content = perlin::ui::engine::content;
    namespace host = perlin::ui::engine_host;

    int gFailed{};
    void Check(bool ok, const char* what) {
        if (!ok) {
            std::fprintf(stderr, "FAIL %s\n", what);
            ++gFailed;
        }
    }

    void Write(const std::filesystem::path& path, std::string_view text) {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
    }

    std::string Read(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    }
} // namespace

int main() {
    const auto base = std::filesystem::temp_directory_path() / "perlin_ui_engine_content";
    std::error_code error;
    std::filesystem::remove_all(base, error);
    const auto low = base / "low";
    const auto high = base / "high";

    // Low priority layer: a full screen, a language file and a malformed document.
    Write(low / "ui/_ui_defs.json", R"({"ui_defs":["ui/screen.json"]})");
    Write(low / "ui/screen.json", R"({
        "namespace": "layer",
        "root": { "type": "screen", "controls": [
            { "label": { "type": "label", "text": "low", "bindings": [
                { "binding_type": "global", "binding_name": "#value", "binding_name_override": "text" } ] } }
        ] }
    })");
    Write(low / "ui/broken.json", R"({ "namespace": "layer", "root": { "type": "screen", )");
    Write(low / "texts/en_US.lang", "greeting=hello\nshared=low\n");
    Write(low / "font/font_metadata.json", R"({ "version": 3, "fonts": {}, "font_aliases": {} })");

    // High priority layer: overrides the same screen and the same language key.
    Write(high / "ui/screen.json", R"({
        "namespace": "layer",
        "root@layer.root": { "controls": [
            { "label": { "type": "label", "text": "high" } }
        ] }
    })");
    Write(high / "texts/en_US.lang", "shared=high\nextra=1\n");

    const auto lowLayer = host::readDirectoryLayer(low.string(), "low");
    const auto highLayer = host::readDirectoryLayer(high.string(), "high");
    Check(!lowLayer.mFiles.empty(), "the low layer contributes files");
    Check(!highLayer.mFiles.empty(), "the high layer contributes files");
    for (const auto& [path, bytes] : lowLayer.mFiles) {
        if (path == "ui/screen.json") Check(!bytes.empty(), "the screen bytes are read verbatim");
    }

    // Files are collected lowest priority first, so the later layer wins.
    const std::vector<host::PackLayer> layers{ lowLayer, highLayer };
    const auto built = host::buildEngineContent(layers, 7, {});

    Check(built.mGeneration == 7, "the content snapshot carries the caller's generation");
    Check(built.mDocuments != nullptr, "a document set is produced");
    Check(built.mStrings != nullptr, "a string table is produced");
    Check(built.mFonts != nullptr, "font data is produced even without font files");
    if (!built.mDocuments) return 1;

    const auto& documents = *built.mDocuments;
    const auto screen = documents.mByPath.find("ui/screen.json");
    Check(screen != documents.mByPath.end(), "the screen document is indexed");
    Check(screen != documents.mByPath.end() && screen->second.size() == 2,
          "both layers of the screen document are retained in priority order");
    Check(documents.mUiDefs.size() == 1, "the manifest lists the screen");
    Check(!documents.mErrors.empty(), "the malformed document is reported as an error");

    bool reportedBroken = false;
    for (const auto& issue : documents.mErrors)
        if (issue.mPath == "ui/broken.json") reportedBroken = true;
    Check(reportedBroken, "the error names the offending document");

    if (built.mStrings) {
        const auto shared = built.mStrings->mEntries.find("shared");
        Check(shared != built.mStrings->mEntries.end(), "a merged language key is present");
        Check(shared != built.mStrings->mEntries.end() && shared->second.mValue == "high",
              "the later layer wins a duplicate language key");
        Check(built.mStrings->mEntries.contains("greeting"), "a key only the low layer defines survives");
        Check(built.mStrings->mEntries.contains("extra"), "a key only the high layer defines is merged in");
    }

    // A missing directory yields an empty layer instead of throwing.
    const auto missing = host::readDirectoryLayer((base / "absent").string(), "absent");
    Check(missing.mFiles.empty(), "a missing directory produces an empty layer");

    std::filesystem::remove_all(base, error);
    if (gFailed) {
        std::fprintf(stderr, "%d check(s) failed\n", gFailed);
        return 1;
    }
    std::printf("[ui_engine_content] PASS\n");
    return 0;
}
