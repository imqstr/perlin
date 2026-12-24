#include "client/systems/javashaders/TransformInternal.hpp"
#include "client/systems/javashaders/SamplerRename.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <cstring>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace perlin::jshader {
    using namespace transform;
    const std::vector<UniformDecl>& BuiltinUniformDecls() {
        static const std::vector<UniformDecl> decls = {
            {"iris_ModelViewMat", "mat4", "", 0},   {"iris_ModelViewMatInverse", "mat4", "", 0},
            {"iris_ProjMat", "mat4", "", 0},        {"iris_ProjMatInverse", "mat4", "", 0},
            {"iris_NormalMat", "mat3", "", 0},      {"iris_TextureMat", "mat4", "2", 2},
            {"iris_FogColor", "vec4", "", 0},       {"iris_FogDensity", "float", "", 0},
            {"iris_FogStart", "float", "", 0},      {"iris_FogEnd", "float", "", 0},
            {"iris_FogScale", "float", "", 0},      {"iris_ViewHeight", "float", "", 0},
            {"iris_ColorModulator", "vec4", "", 0},
        };
        return decls;
    }

    namespace {
        struct TessInterface {
            std::string output, input;
        };

        bool LinkTessInterface(const StageResult& producer, const StageResult& consumer,
                               TessInterface& result, std::string& error) {
            const bool arrayOutput = producer.stage == Stage::TessControl;
            const bool arrayInput = consumer.stage == Stage::TessControl ||
                                    consumer.stage == Stage::TessEvaluation ||
                                    consumer.stage == Stage::Geometry;
            struct Entry {
                const InterfaceVar* var;
                int location;
                int slots;
            };
            std::vector<Entry> entries;
            std::set<int> used;
            const auto valid = [&](const InterfaceVar& v, bool perVertex) {
                if (v.nestedArray || v.arrayCount < 0 ||
                    !(IsPlainVaryingType(v.type) || v.type.starts_with("mat")))
                    return false;
                // Only the outer per-control-point array is implicit in location
                // assignment. Ordinary and patch arrays require fixed lengths.
                if (perVertex && !v.patch)
                    return v.array;
                return !v.array || (v.arrayCount > 0 && v.arrayCount <= 128 / TypeSlots(v.type));
            };
            const auto declare = [](const InterfaceVar& v, int location, bool output) {
                std::string s = "layout(location = " + std::to_string(location) + ") ";
                if (v.patch)
                    s += "patch ";
                if (!v.interpolation.empty())
                    s += v.interpolation + " ";
                s += std::string(output ? "out " : "in ") + v.type + " " + v.name;
                if (v.array)
                    s += v.arrayCount > 0 ? "[" + std::to_string(v.arrayCount) + "]" : "[]";
                return s + ";\n";
            };
            for (const InterfaceVar& v : producer.outputs) {
                if (!valid(v, arrayOutput) || (v.patch && !arrayOutput)) {
                    error = "unsupported tessellation output interface: " + v.name;
                    return false;
                }
                const int elements = v.array && (!arrayOutput || v.patch) ? v.arrayCount : 1;
                entries.push_back({&v, v.location, TypeSlots(v.type) * elements});
            }
            std::vector<size_t> matches;
            std::set<size_t> matchedOutputs;
            for (const InterfaceVar& v : consumer.inputs) {
                if (!valid(v, arrayInput) || (v.patch && consumer.stage != Stage::TessEvaluation)) {
                    error = "unsupported tessellation input interface: " + v.name;
                    return false;
                }
                // An explicitly located input matches an explicitly located output
                // before considering names (names may differ between GLSL stages).
                auto it = entries.end();
                if (v.location >= 0)
                    it = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) {
                        return e.location == v.location && e.var->patch == v.patch;
                    });
                if (it == entries.end())
                    it = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) {
                        return e.var->name == v.name && e.var->patch == v.patch;
                    });
                if (it == entries.end() || it->var->type != v.type ||
                    (v.location >= 0 && it->location >= 0 && v.location != it->location)) {
                    error = "unmatched tessellation stage input: " + v.name;
                    return false;
                }
                const bool outputValueArray = it->var->array && (!arrayOutput || it->var->patch);
                const bool inputValueArray = v.array && (!arrayInput || v.patch);
                if (outputValueArray != inputValueArray ||
                    (inputValueArray && it->var->arrayCount != v.arrayCount)) {
                    error = "tessellation varying array mismatch: " + v.name;
                    return false;
                }
                const size_t index = static_cast<size_t>(it - entries.begin());
                if (!matchedOutputs.insert(index).second) {
                    error = "duplicate tessellation stage input: " + v.name;
                    return false;
                }
                if (v.location >= 0)
                    it->location = v.location;
                matches.push_back(index);
            }
            for (const Entry& e : entries) {
                if (e.location < 0)
                    continue;
                if (e.location > 127 || e.slots > 128 - e.location) {
                    error = "tessellation interface location out of range";
                    return false;
                }
                for (int i = 0; i < e.slots; ++i)
                    if (!used.insert(e.location + i).second) {
                        error = "overlapping tessellation interface locations";
                        return false;
                    }
            }
            for (Entry& e : entries) {
                if (e.location < 0) {
                    for (int loc = 0; loc + e.slots <= 128; ++loc) {
                        bool available = true;
                        for (int i = 0; i < e.slots; ++i)
                            available = available && !used.contains(loc + i);
                        if (!available)
                            continue;
                        e.location = loc;
                        for (int i = 0; i < e.slots; ++i)
                            used.insert(loc + i);
                        break;
                    }
                    if (e.location < 0) {
                        error = "tessellation interface location budget exhausted";
                        return false;
                    }
                }
                result.output += declare(*e.var, e.location, true);
            }
            for (size_t i = 0; i < matches.size(); ++i)
                result.input += declare(consumer.inputs[i], entries[matches[i]].location, false);
            return true;
        }

        bool ExtractTessLayout(std::string& body, Stage stage, std::string& layout, std::string& error) {
            static const std::regex declaration(R"(\blayout\s*\(([^)]*)\)\s*(in|out)\s*;)");
            std::smatch match;
            bool topology = false;
            for (size_t at; (at = FindMatch(body, "layout", declaration, match)) != std::string::npos;) {
                const std::string fields = StripSpace(match[1].str());
                if (stage == Stage::TessControl && match[2] == "out" && fields == "vertices=3")
                    topology = true;
                if (stage == Stage::TessEvaluation && match[2] == "in") {
                    std::stringstream stream(fields);
                    std::string token;
                    while (std::getline(stream, token, ','))
                        topology = topology || token == "triangles";
                }
                layout += match[0].str() + "\n";
                body.erase(at, static_cast<size_t>(match.length()));
            }
            if (!topology) {
                error = "tessellation requires 3 control outputs and a triangle evaluation domain";
                return false;
            }
            return true;
        }
    }

    ProgramResult TransformProgram(const ExpandedSource& vertexSource, const ExpandedSource& fragmentSource,
                                   const TransformOptions& options, const ExpandedSource* tessControl,
                                   const ExpandedSource* tessEvaluation, const ExpandedSource* geometry) {
        ProgramResult program;
        program.tessellated = tessControl || tessEvaluation;
        program.geometryEnabled = geometry != nullptr;
        const bool multiStage = program.tessellated || program.geometryEnabled;
        if (geometry && (program.tessellated || !geometry->ok || geometry->text.empty() ||
                         vertexSource.text.empty() || fragmentSource.text.empty())) {
            program.error =
                "geometry requires explicit valid vertex/geometry/fragment sources (no combined tessellation yet)";
            return program;
        }
        if (!vertexSource.ok || !fragmentSource.ok) {
            program.error = !vertexSource.ok ? "vertex source: " + vertexSource.error
                                             : "fragment source: " + fragmentSource.error;
            return program;
        }
        if (program.tessellated) {
            if (!tessControl || !tessEvaluation || !tessControl->ok || !tessEvaluation->ok ||
                tessControl->text.empty() || tessEvaluation->text.empty()) {
                if (tessControl && !tessControl->ok)
                    program.error = "tessellation control source: " + tessControl->error;
                else if (tessEvaluation && !tessEvaluation->ok)
                    program.error = "tessellation evaluation source: " + tessEvaluation->error;
                else
                    program.error = "tessellation requires both valid control and evaluation stages";
                return program;
            }
            if (vertexSource.text.empty() || fragmentSource.text.empty()) {
                program.error = "tessellation requires explicit vertex and fragment stages";
                return program;
            }
            program.patchControlPoints = 3;
        }
        static const char* kDefaultVertex =
            "#version 120\nvarying vec4 color;\nvarying vec2 texcoord;\nvoid main(){ gl_Position = "
            "ftransform(); texcoord = gl_MultiTexCoord0.st; color = gl_Color; }\n";
        static const char* kDefaultFragment =
            "#version 120\nuniform sampler2D iris_texture_default;\nvarying vec4 color;\nvarying vec2 "
            "texcoord;\nvoid main(){ gl_FragData[0] = texture2D(iris_texture_default, texcoord) * color; }\n";
        std::string vs = vertexSource.text.empty() ? kDefaultVertex : vertexSource.text;
        {
            static const std::regex instanceUniform(
                R"(uniform\s+(?:highp\s+|mediump\s+|lowp\s+)?int\s+instanceId\s*;)");
            if (vs.contains("instanceId"))
                vs = std::regex_replace(vs, instanceUniform, "#define instanceId gl_InstanceID\n");
        }
        const std::string fs = fragmentSource.text.empty() ? kDefaultFragment : fragmentSource.text;
        program.vertex = TransformStage(Stage::Vertex, vs, options);
        program.fragment = TransformStage(Stage::Fragment, fs, options);
        if (program.tessellated) {
            program.tessControl = TransformStage(Stage::TessControl, tessControl->text, options);
            program.tessEvaluation = TransformStage(Stage::TessEvaluation, tessEvaluation->text, options);
        }
        if (program.geometryEnabled)
            program.geometry = TransformStage(Stage::Geometry, geometry->text, options);
        if (!program.ok())
            return program;

        const bool dynamicLights = options.dynamicLights && program.vertex.vertexInputs.uv2 &&
                                   (options.availableAttribs & AttribBit(kAttribPosition)) &&
                                   (options.availableAttribs & AttribBit(kAttribTexCoord5));
        if (dynamicLights) {
            program.vertex.vertexInputs.position = true;
            auto& uniforms = program.vertex.uniforms;
            auto add = [&](UniformDecl d) {
                if (std::none_of(uniforms.begin(), uniforms.end(), [&](const auto& u) {
                        return u.name == d.name;
                    }))
                    uniforms.push_back(std::move(d));
            };
            add({"iris_ModelViewMat", "mat4", "", 0});
            add({"gbufferModelViewInverse", "mat4", "", 0});
            add({"perlinDynamicLights", "vec4", "8", 8});
            add({"perlinDynamicCount", "float", "", 0});
        }
        {
            std::vector<UniformDecl> merged;
            for (StageResult* stage : program.MutableStages()) {
                for (const UniformDecl& u : stage->uniforms) {
                    const auto found = std::find_if(merged.begin(), merged.end(), [&](const auto& m) {
                        return m.name == u.name;
                    });
                    if (found == merged.end())
                        merged.push_back(u);
                    else if (found->type != u.type || found->arrayCount != u.arrayCount) {
                        program.error = "uniform '" + u.name + "' has incompatible stage declarations";
                        return program;
                    }
                }
            }
            program.uniforms = std::move(merged);
            for (StageResult* stage : program.MutableStages())
                stage->uniforms = program.uniforms;
        }

        std::map<std::string, int> samplerBindings;
        {
            std::set<int> used;
            for (const StageResult* st : program.Stages())
                for (const SamplerDecl& smp : st->samplers) {
                    const auto fixed = options.fixedSamplerSlots.find(smp.name);
                    if (fixed != options.fixedSamplerSlots.end()) {
                        samplerBindings[smp.name] = fixed->second;
                        used.insert(fixed->second);
                    }
                }
            int cursor = 0;
            for (const StageResult* st : program.Stages())
                for (const SamplerDecl& smp : st->samplers) {
                    if (samplerBindings.contains(smp.name))
                        continue;
                    while (used.contains(cursor))
                        cursor++;
                    samplerBindings[smp.name] = cursor;
                    used.insert(cursor);
                }
        }

        // Legacy SEUS PTGI HRR shadow fragments declare inputs omitted by
        // their geometry stage. Only repair this specific interface: its
        // emitted volume triangles were already filtered by the geometry
        // stage and its water block ID is 8 (legacy 9 also accepted).
        std::string geometryFragmentCompatibility;
        if (program.geometryEnabled) {
            const auto has = [](const auto& vars, const char* name, const char* type) {
                return std::ranges::any_of(vars, [&](const InterfaceVar& v) {
                    return v.name == name && v.type == type;
                });
            };
            const auto& outputs = program.geometry.outputs;
            if (has(outputs, "mcEntity", "float") && has(outputs, "materialIDs", "float") &&
                has(program.geometry.inputs, "vMCEntity", "float") &&
                has(program.fragment.inputs, "invalidForVolume", "float") &&
                has(program.fragment.inputs, "isWater", "float") &&
                has(program.fragment.inputs, "isStainedGlass", "float")) {
                std::erase_if(program.fragment.inputs, [&](const InterfaceVar& v) {
                    if (v.type != "float" || has(outputs, v.name.c_str(), "float"))
                        return false;
                    if (v.name == "isWater") {
                        geometryFragmentCompatibility +=
                            "#define isWater float(mcEntity == 8.0 || mcEntity == 9.0)\n";
                        return true;
                    }
                    if (v.name == "invalidForVolume") {
                        geometryFragmentCompatibility += "#define invalidForVolume 0.0\n";
                        return true;
                    }
                    return v.name == "isStainedGlass" && !UsesWord(program.fragment.glsl, v.name);
                });
                program.notes.push_back("legacy SEUS shadow varying compatibility");
            }
        }
        TessInterface vertexControl, controlEvaluation, evaluationFragment;
        if (program.geometryEnabled) {
            for (const StageResult* stage : program.Stages())
                if (HasFlag(stage->glsl, "FOGCOORD") || HasFlag(stage->glsl, "FRONTCOLOR")) {
                    program.error = "legacy implicit varyings are unsupported across geometry stages";
                    return program;
                }
            if (!LinkTessInterface(program.vertex, program.geometry, vertexControl, program.error) ||
                !LinkTessInterface(program.geometry, program.fragment, evaluationFragment, program.error))
                return program;
        }
        if (program.tessellated) {
            for (const StageResult* stage : program.Stages())
                if (HasFlag(stage->glsl, "FOGCOORD") || HasFlag(stage->glsl, "FRONTCOLOR")) {
                    program.error = "legacy implicit varyings are unsupported across tessellation stages";
                    return program;
                }
            if (!LinkTessInterface(program.vertex, program.tessControl, vertexControl, program.error) ||
                !LinkTessInterface(program.tessControl, program.tessEvaluation, controlEvaluation,
                                   program.error) ||
                !LinkTessInterface(program.tessEvaluation, program.fragment, evaluationFragment,
                                   program.error))
                return program;
        }

        struct Link {
            std::string type, interp;
            int arrayCount = 0;
            int location = -1;
            bool inVertexOut = false, inFragmentIn = false;
        };
        std::map<std::string, Link> links;
        bool fogCoord =
            HasFlag(program.vertex.glsl, "FOGCOORD") || HasFlag(program.fragment.glsl, "FOGCOORD");
        for (const InterfaceVar& v : program.vertex.outputs) {
            Link& l = links[v.name];
            l.type = v.type;
            l.interp = v.interpolation;
            l.arrayCount = v.arrayCount;
            l.inVertexOut = true;
            if (v.location >= 0)
                l.location = v.location;
        }
        for (const InterfaceVar& v : program.fragment.inputs) {
            Link& l = links[v.name];
            if (l.type.empty()) {
                l.type = v.type;
                l.arrayCount = v.arrayCount;
            }
            if (l.interp.empty())
                l.interp = v.interpolation;
            l.inFragmentIn = true;
            if (v.location >= 0 && l.location < 0)
                l.location = v.location;
        }
        const bool frontColor = HasFlag(program.fragment.glsl, "FRONTCOLOR");
        if (frontColor) {
            Link& l = links["iris_FrontColorIn"];
            l.type = "vec4";
            l.inVertexOut = l.inFragmentIn = true;
        }
        if (fogCoord) {
            Link& l = links["iris_FogFragCoord"];
            l.type = "float";
            l.inVertexOut = l.inFragmentIn = true;
        }
        const std::string allGlsl = program.vertex.glsl + "\n" + program.fragment.glsl;
        const auto piecesOf = [&](const Link& l) {
            if (l.arrayCount > 0 || IsPlainVaryingType(l.type))
                return std::vector<VaryingPiece>{};
            return FlattenVarying(allGlsl, l.type);
        };
        const auto slotsOf = [&](const Link& l) {
            if (const auto pieces = piecesOf(l); !pieces.empty())
                return static_cast<int>(pieces.size());
            int per = TypeSlots(l.type);
            if (per == 1)
                if (const int members = StructSlots(allGlsl, l.type); members > 0)
                    per = members;
            return per * std::max(1, l.arrayCount);
        };
        std::set<int> taken;
        for (const auto& kv : links)
            if (kv.second.location >= 0) {
                const int slots = slotsOf(kv.second);
                for (int s = 0; s < slots; s++)
                    taken.insert(kv.second.location + s);
            }
        int next = 0;
        for (auto& kv : links) {
            Link& l = kv.second;
            if (l.location >= 0)
                continue;
            const int slots = slotsOf(l);
            for (;;) {
                bool free = true;
                for (int s = 0; s < slots; s++)
                    if (taken.contains(next + s)) {
                        free = false;
                        break;
                    }
                if (free)
                    break;
                next++;
            }
            l.location = next;
            for (int s = 0; s < slots; s++)
                taken.insert(next + s);
            next += slots;
        }

        auto varyingDecl = [&](const std::string& name, const Link& l, bool out, std::string* copy = nullptr,
                               bool zero = false) {
            if (const auto pieces = piecesOf(l); !pieces.empty()) {
                std::string s = l.type + " " + name + ";\n";
                for (size_t i = 0; i < pieces.size(); i++) {
                    const std::string piece = name + "__" + pieces[i].suffix;
                    s += "layout(location = " + std::to_string(l.location + static_cast<int>(i)) + ") ";
                    if (!l.interp.empty())
                        s += l.interp + " ";
                    s += std::string(out ? "out " : "in ") + pieces[i].type + " " + piece + ";\n";
                    if (copy) {
                        const bool real = pieces[i].type == "float" || pieces[i].type.starts_with("vec");
                        const std::string zeroValue =
                            real ? pieces[i].type + "(0.0)" : pieces[i].type + "(0)";
                        if (out)
                            *copy +=
                                "    " + piece + " = " + (zero ? zeroValue : name + pieces[i].access) + ";\n";
                        else
                            *copy += "    " + name + pieces[i].access + " = " + piece + ";\n";
                    }
                }
                return s;
            }
            if (l.arrayCount > 0 && l.type.starts_with("mat") && l.type.size() >= 4) {
                const int cols = l.type[3] - '0';
                const int rows = l.type.size() == 6 && l.type[4] == 'x' ? l.type[5] - '0' : cols;
                const std::string colType = "vec" + std::to_string(rows);
                std::string s = l.type + " " + name + "[" + std::to_string(l.arrayCount) + "];\n";
                for (int i = 0; i < l.arrayCount; i++)
                    for (int j = 0; j < cols; j++) {
                        const std::string piece = name + "__m" + std::to_string(i) + "_" + std::to_string(j);
                        const std::string access = "[" + std::to_string(i) + "][" + std::to_string(j) + "]";
                        s += "layout(location = " + std::to_string(l.location + i * cols + j) + ") ";
                        if (!l.interp.empty())
                            s += l.interp + " ";
                        s += std::string(out ? "out " : "in ") + colType + " " + piece + ";\n";
                        if (copy) {
                            if (out)
                                *copy += "    " + piece + " = " + (zero ? colType + "(0.0)" : name + access) +
                                         ";\n";
                            else
                                *copy += "    " + name + access + " = " + piece + ";\n";
                        }
                    }
                return s;
            }
            std::string s = "layout(location = " + std::to_string(l.location) + ") ";
            if (!l.interp.empty())
                s += l.interp + " ";
            s += out ? "out " : "in ";
            s += l.type + " " + name;
            if (l.arrayCount > 0)
                s += "[" + std::to_string(l.arrayCount) + "]";
            return s + ";\n";
        };

        const auto sharedPrelude = [&](StageResult& r, bool) {
            return SharedPrelude(r, options, samplerBindings);
        };

        {
            StageResult& r = program.vertex;
            std::string head = "#version 450\n";
            std::string text = sharedPrelude(r, true);
            const size_t sep = text.find('\x01');
            std::string samplerText = text.substr(0, sep), body = text.substr(sep + 1);
            std::string attrs;
            const VertexInputs& vi = r.vertexInputs;
            auto have = [&](int loc) {
                return (options.availableAttribs >> loc) & 1u;
            };
            auto emitAttr = [&](int loc, const std::string& type, const std::string& name,
                                const std::string& fallback) {
                if (have(loc))
                    attrs += "layout(location = " + std::to_string(loc) + ") in " + type + " " + name + ";\n";
                else
                    attrs += type + " " + name + " = " + fallback + ";\n";
            };
            if (vi.position)
                emitAttr(kAttribPosition, "vec3", "iris_Position", "vec3(0.0)");
            if (vi.color)
                emitAttr(kAttribColor0, "vec4", "iris_Color", "vec4(1.0)");
            if (vi.uv0)
                emitAttr(kAttribTexCoord0, "vec2", "iris_UV0", "vec2(0.0)");
            if (vi.uv1)
                emitAttr(kAttribTexCoord1, "vec2", "iris_UV1", "vec2(0.0)");
            if (vi.normal)
                emitAttr(kAttribNormal, "vec3", "iris_Normal", "vec3(0.0, 1.0, 0.0)");
            if (vi.uv2) {
                emitAttr(kAttribTexCoord5, "vec2", dynamicLights ? "iris_UV2Raw" : "iris_UV2", "vec2(240.0)");
                if (dynamicLights)
                    attrs += "vec2 iris_UV2;\n";
            }
            int userAttrib = 0;
            for (const InterfaceVar& v : r.inputs) {
                int loc;
                if (v.name == "mc_Entity")
                    loc = kAttribTexCoord2;
                else if (v.name == "mc_midTexCoord")
                    loc = kAttribTexCoord3;
                else if (v.name == "at_tangent")
                    loc = kAttribTangent;
                else if (v.name == "at_midBlock")
                    loc = kAttribTexCoord4;
                else
                    loc = kAttribTexCoord6 + userAttrib++;
                if (loc > kAttribTexCoord15) {
                    r.ok = false;
                    r.error = "too many vertex attributes";
                }
                std::string fallback = v.type + "(0.0)";
                if (v.name == "mc_Entity")
                    fallback = v.type == "float" ? "-1.0" : v.type + "(-1.0)";
                else if (v.name == "at_tangent")
                    fallback = v.type == "vec4" ? "vec4(1.0, 0.0, 0.0, 1.0)" : fallback;
                if (!v.type.starts_with("vec") && v.type != "float")
                    fallback = v.type + "(0)";
                emitAttr(loc, v.type, v.name, fallback);
            }
            body = str::ReplaceAll(body, "/*ATTR*/", "");
            std::string varyings, flatCopy;
            if (multiStage)
                varyings = vertexControl.output;
            for (const InterfaceVar& v : r.outputs) {
                if (multiStage)
                    break;
                const Link& l = links[v.name];
                varyings += varyingDecl(v.name, l, true, &flatCopy);
            }
            if (fogCoord)
                varyings += varyingDecl("iris_FogFragCoord", links["iris_FogFragCoord"], true);
            if (frontColor)
                varyings += varyingDecl("iris_FrontColorIn", links["iris_FrontColorIn"], true);

            std::string zeroFill;
            for (const auto& [linkName, l] : links) {
                if (multiStage || !l.inFragmentIn || l.inVertexOut)
                    continue;
                varyings += varyingDecl(linkName, l, true, &flatCopy, true);
                if (!piecesOf(l).empty())
                    continue;
                const std::string zero =
                    l.type.starts_with("mat") || l.type.starts_with("vec") || l.type == "float"
                        ? l.type + "(0.0)"
                        : l.type + "(0)";
                if (l.arrayCount > 0)
                    zeroFill += "    for (int i = 0; i < " + std::to_string(l.arrayCount) + "; i++) " +
                                linkName + "[i] = " + zero + ";\n";
                else
                    zeroFill += "    " + linkName + " = " + zero + ";\n";
            }
            body = str::ReplaceAll(body, "/*VARYING_OUT*/", "");
            std::string prelude;
            prelude += "#define PERLIN_VULKAN_GLSL 1\n";
            if (HasFlag(r.glsl, "SHADOW2D"))
                prelude += "#define iris_shadow2D(s, c) vec4(textureLod(s, c, 0.0))\n";
            if (HasFlag(r.glsl, "SHADOW2DLOD"))
                prelude += "#define iris_shadow2DLod(s, c, l) vec4(textureLod(s, c, l))\n";
            if (HasFlag(r.glsl, "SHADOW2DPROJ"))
                prelude += "#define iris_shadow2DProj(s, c) vec4(textureProj(s, c))\n";

            if (body.contains("iris_FrontColorSink"))
                prelude += "vec4 iris_FrontColorSink;\n";
            if (body.contains("mc_chunkFade") && !attrs.contains("mc_chunkFade"))
                prelude += "const float mc_chunkFade = 1.0;\n";
            std::string lightInit;
            if (dynamicLights)
                lightInit = R"glsl(
    iris_UV2 = iris_UV2Raw;
    if (perlinDynamicCount > 0.0) {
        vec3 relative = (gbufferModelViewInverse * iris_ModelViewMat * vec4(iris_Position, 1.0)).xyz;
        float level = iris_UV2Raw.x / 16.0;
        for (int i = 0; i < clamp(int(perlinDynamicCount), 0, 8); ++i) {
            vec4 light = perlinDynamicLights[i];
            level = max(level, light.w - length(relative - light.xyz));
        }
        iris_UV2.x = clamp(level * 16.0, 0.0, 240.0);
    }
)glsl";
            std::string footer =
                "\nvoid main() {\n" + zeroFill + lightInit + "    iris_user_main();\n" + flatCopy;
            if (frontColor)
                footer += std::string("    iris_FrontColorIn = ") +
                          (body.contains("iris_FrontColorSink") ? "iris_FrontColorSink" : "vec4(1.0)") +
                          ";\n";
            if (options.flipVertexY && !multiStage)
                footer += "    gl_Position.y = -gl_Position.y;\n";
            if (options.zeroToOneDepth && !multiStage)
                footer += "    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;\n";
            footer += "}\n";
            const std::string structs = HoistStructs(body);
            r.glsl = head + structs + attrs + varyings + samplerText + prelude + body + footer;
        }
        {
            StageResult& r = program.fragment;
            const std::string flagsSource = r.glsl;
            std::string head = "#version 450\n";
            std::string text = sharedPrelude(r, false);
            const size_t sep = text.find('\x01');
            std::string samplerText = text.substr(0, sep), body = text.substr(sep + 1);
            std::string varyings, flatLoad;
            if (multiStage)
                varyings = evaluationFragment.input;
            for (const InterfaceVar& v : r.inputs) {
                if (multiStage)
                    break;
                const Link& l = links[v.name];
                varyings += varyingDecl(v.name, l, false, &flatLoad);
            }
            if (fogCoord)
                varyings += varyingDecl("iris_FogFragCoord", links["iris_FogFragCoord"], false);
            if (frontColor)
                varyings += varyingDecl("iris_FrontColorIn", links["iris_FrontColorIn"], false);
            body = str::ReplaceAll(body, "/*VARYING_IN*/", "");
            std::string outs;
            std::set<int> usedLoc;
            for (const InterfaceVar& v : r.outputs)
                if (v.location >= 0)
                    usedLoc.insert(v.location);
            int loc = 0;
            std::vector<std::pair<int, InterfaceVar>> placed;
            for (const InterfaceVar& v : r.outputs) {
                int l = v.location;
                if (l < 0) {
                    while (usedLoc.contains(loc))
                        loc++;
                    l = loc;
                    usedLoc.insert(l);
                }
                placed.emplace_back(l, v);
            }
            const int fragData = FlagNumber(flagsSource, "FRAGDATA");
            for (int i = 0; i < fragData; i++) {
                if (usedLoc.contains(i) && !HasFlag(flagsSource, "NEVER")) {
                    bool user = false;
                    for (auto& p : placed)
                        if (p.first == i)
                            user = true;
                    if (user)
                        continue;
                }
                outs += "layout(location = " + std::to_string(i) + ") out vec4 iris_FragData" +
                        std::to_string(i) + ";\n";
                usedLoc.insert(i);
            }
            for (auto& p : placed) {
                outs += "layout(location = " + std::to_string(p.first) + ") out " + p.second.type + " " +
                        p.second.name;
                if (p.second.arrayCount > 0)
                    outs += "[" + std::to_string(p.second.arrayCount) + "]";
                outs += ";\n";
                r.drawBuffers.push_back(p.first);
                if (!UsesWord(body, p.second.name))
                    r.silentOutputs.push_back(p.first);
            }
            for (int i = 0; i < fragData; i++) {
                r.drawBuffers.push_back(i);
                if (!usedLoc.contains(i) || std::ranges::any_of(placed, [&](const auto& p) {
                        return p.first == i;
                    }))
                    continue;
                if (!UsesWord(body, "iris_FragData" + std::to_string(i)) && !body.contains("iris_FragData["))
                    r.silentOutputs.push_back(i);
            }
            std::ranges::sort(r.drawBuffers);
            r.drawBuffers.erase(std::unique(r.drawBuffers.begin(), r.drawBuffers.end()), r.drawBuffers.end());
            body = str::ReplaceAll(body, "/*FRAGOUT*/", "");

            std::string prelude;
            if (HasFlag(flagsSource, "SHADOW2D"))
                prelude += options.explicitLod ? "#define iris_shadow2D(s, c) vec4(textureLod(s, c, 0.0))\n"
                                               : "#define iris_shadow2D(s, c) vec4(texture(s, c))\n";
            if (HasFlag(flagsSource, "SHADOW2DLOD"))
                prelude += "#define iris_shadow2DLod(s, c, l) vec4(textureLod(s, c, l))\n";
            if (HasFlag(flagsSource, "SHADOW2DPROJ"))
                prelude += "#define iris_shadow2DProj(s, c) vec4(textureProj(s, c))\n";
            std::string fragCoord;
            std::string mainPrefix;
            if (options.flipFragCoordY && HasFlag(flagsSource, "FRAGCOORD")) {
                fragCoord = "vec4 iris_FragCoord;\n";
                mainPrefix = "    iris_FragCoord = vec4(gl_FragCoord.x, iris_ViewHeight - gl_FragCoord.y, "
                             "gl_FragCoord.z, gl_FragCoord.w);\n";
            }

            std::string alphaTest;
            if (!options.alphaTest.empty() && outs.contains(" out vec4 iris_FragData0;"))
                alphaTest = "    if (!(iris_FragData0.a " + options.alphaTest + ")) discard;\n";
            std::string footer =
                "\nvoid main() {\n" + mainPrefix + flatLoad + "    iris_user_main();\n" + alphaTest + "}\n";
            const std::string structs = HoistStructs(body);
            r.glsl = head + structs + varyings + outs + samplerText + prelude + fragCoord +
                     geometryFragmentCompatibility + body + footer;
            if (!mainPrefix.empty() && !r.glsl.contains("IrisGlobals")) {
                r.ok = false;
                r.error = "internal: iris_ViewHeight requested without uniform block";
            }
        }
        if (program.tessellated) {
            for (StageResult* r : {&program.tessControl, &program.tessEvaluation}) {
                const bool control = r->stage == Stage::TessControl;
                const std::string flags = r->glsl;
                const std::string text = sharedPrelude(*r, false);
                const size_t sep = text.find('\x01');
                std::string body = text.substr(sep + 1);
                std::string layout;
                if (!ExtractTessLayout(body, r->stage, layout, program.error))
                    return program;
                body = str::ReplaceAll(body, "/*VARYING_IN*/", "");
                body = str::ReplaceAll(body, "/*VARYING_OUT*/", "");
                std::string prelude = "#define PERLIN_VULKAN_GLSL 1\n";
                if (HasFlag(flags, "SHADOW2D"))
                    prelude += "#define iris_shadow2D(s,c) vec4(textureLod(s,c,0.0))\n";
                if (HasFlag(flags, "SHADOW2DLOD"))
                    prelude += "#define iris_shadow2DLod(s,c,l) vec4(textureLod(s,c,l))\n";
                if (HasFlag(flags, "SHADOW2DPROJ"))
                    prelude += "#define iris_shadow2DProj(s,c) vec4(textureProj(s,c))\n";
                std::string footer = "\nvoid main() {\n    iris_user_main();\n";
                if (!control && options.flipVertexY)
                    footer += "    gl_Position.y = -gl_Position.y;\n";
                if (!control && options.zeroToOneDepth)
                    footer += "    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;\n";
                const std::string structs = HoistStructs(body);
                r->glsl = "#version 450\n" + layout + structs +
                          (control ? vertexControl.input + controlEvaluation.output
                                   : controlEvaluation.input + evaluationFragment.output) +
                          text.substr(0, sep) + prelude + body + footer + "}\n";
            }
        }
        if (program.geometryEnabled) {
            StageResult& r = program.geometry;
            const std::string flags = r.glsl;
            const std::string text = sharedPrelude(r, false);
            const size_t sep = text.find('\x01');
            std::string body = text.substr(sep + 1), layout;
            static const std::regex declaration(R"(\blayout\s*\(([^)]*)\)\s*(in|out)\s*;)");
            std::smatch match;
            bool triangles = false, strip = false;
            for (size_t at; (at = FindMatch(body, "layout", declaration, match)) != std::string::npos;) {
                const std::string fields = StripSpace(match[1].str());
                triangles = triangles || (match[2] == "in" && fields == "triangles");
                strip = strip || (match[2] == "out" && fields.contains("triangle_strip") &&
                                  fields.contains("max_vertices="));
                layout += match[0].str() + "\n";
                body.erase(at, static_cast<size_t>(match.length()));
            }
            if (!triangles || !strip) {
                program.error = "geometry currently requires triangle input and triangle-strip output";
                return program;
            }
            body = str::ReplaceAll(body, "/*VARYING_IN*/", "");
            body = str::ReplaceAll(body, "/*VARYING_OUT*/", "");
            std::string prelude = "#define PERLIN_VULKAN_GLSL 1\n";
            if (HasFlag(flags, "SHADOW2D"))
                prelude += "#define iris_shadow2D(s,c) vec4(textureLod(s,c,0.0))\n";
            if (HasFlag(flags, "SHADOW2DLOD"))
                prelude += "#define iris_shadow2DLod(s,c,l) vec4(textureLod(s,c,l))\n";
            if (HasFlag(flags, "SHADOW2DPROJ"))
                prelude += "#define iris_shadow2DProj(s,c) vec4(textureProj(s,c))\n";
            // Convert at each emitted vertex, not in the vertex shader or after
            // the geometry main, because user code works in GL clip space.
            prelude += "void iris_emit_vertex() { vec4 saved = gl_Position;\n";
            if (options.flipVertexY)
                prelude += "gl_Position.y = -gl_Position.y;\n";
            if (options.zeroToOneDepth)
                prelude += "gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;\n";
            prelude += "EmitVertex(); gl_Position = saved; }\n#define EmitVertex iris_emit_vertex\n";
            const std::string structs = HoistStructs(body);
            r.glsl = "#version 450\n" + layout + structs + vertexControl.input + evaluationFragment.output +
                     text.substr(0, sep) + prelude + body + "\nvoid main() { iris_user_main(); }\n";
        }
        for (StageResult* stage : program.MutableStages())
            stage->glsl = RepackBlockComponents(stage->glsl);
        program.uniforms = program.vertex.uniforms;
        program.uniformRegs = 0;
        for (const UniformDecl& u : program.uniforms)
            program.uniformRegs += u.regs;
        return program;
    }

    namespace {
        std::string ClampSubscripts(const std::string& text, const std::map<std::string, int>& arrays,
                                    size_t skipFrom, size_t skipTo, int depth) {
            if (depth > 8)
                return text;
            const auto word = [](char c) {
                return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
            };
            std::string out;
            size_t i = 0;
            while (i < text.size()) {
                if (!word(text[i]) || (i > 0 && word(text[i - 1]))) {
                    out += text[i++];
                    continue;
                }
                size_t e = i;
                while (e < text.size() && word(text[e]))
                    e++;
                const std::string name = text.substr(i, e - i);
                const auto it = arrays.find(name);
                out += name;
                if (it == arrays.end() || (i >= skipFrom && i < skipTo) || (i > 0 && text[i - 1] == '.')) {
                    i = e;
                    continue;
                }
                size_t at = e;
                for (int dim = 0; dim < it->second; dim++) {
                    size_t open = at;
                    while (open < text.size() && std::isspace(static_cast<unsigned char>(text[open])))
                        open++;
                    if (open >= text.size() || text[open] != '[')
                        break;
                    int level = 0;
                    size_t close = open;
                    for (; close < text.size(); close++) {
                        if (text[close] == '[')
                            level++;
                        else if (text[close] == ']' && --level == 0)
                            break;
                    }
                    if (close >= text.size())
                        break;
                    const std::string inner =
                        ClampSubscripts(text.substr(open + 1, close - open - 1), arrays, std::string::npos,
                                        std::string::npos, depth + 1);
                    std::string len = name;
                    for (int k = 0; k < dim; k++)
                        len += "[0]";
                    out += text.substr(at, open - at) + "[clamp(int(" + inner + "), 0, " + len +
                           ".length() - 1)]";
                    at = close + 1;
                }
                i = at;
            }
            return out;
        }

        std::string ClampSharedIndices(const std::string& body) {
            if (!body.contains("shared"))
                return body;
            static const std::regex decl(
                R"(\bshared\s+(?:(?:highp|mediump|lowp|precise)\s+)*\w+\s+(\w+)\s*((?:\[[^\]\[;]*\]\s*)+);)");
            std::map<std::string, int> arrays;
            std::vector<std::pair<size_t, size_t>> decls;
            std::smatch match;
            for (size_t at = FindMatch(body, "shared", decl, match); at != std::string::npos;
                 at = FindMatch(body, "shared", decl, match, decls.back().second)) {
                const std::string dims = match[2].str();
                arrays[match[1].str()] = static_cast<int>(std::ranges::count(dims, '['));
                decls.emplace_back(at, at + static_cast<size_t>(match.length(0)));
            }
            if (arrays.empty())
                return body;
            std::string out;
            size_t last = 0;
            for (const auto& [from, to] : decls) {
                out += ClampSubscripts(body.substr(last, from - last), arrays, std::string::npos,
                                       std::string::npos, 0);
                out += body.substr(from, to - from);
                last = to;
            }
            out += ClampSubscripts(body.substr(last), arrays, std::string::npos, std::string::npos, 0);
            return out;
        }
    }

    ComputeResult TransformCompute(const ExpandedSource& source, const TransformOptions& options) {
        ComputeResult out;
        out.stage = TransformStage(Stage::Compute, source.text, options);
        StageResult& r = out.stage;
        if (!r.ok)
            return out;

        const std::string& text = r.glsl;
        std::smatch m;
        static const std::regex local(R"(local_size_([xyz])\s*=\s*([0-9]+))");
        for (size_t at = FindMatch(text, "local_size_", local, m); at != std::string::npos;
             at = FindMatch(text, "local_size_", local, m, at + static_cast<size_t>(m.length(0)))) {
            const int axis = m[1].str()[0] - 'x';
            out.localSize[axis] = static_cast<uint32_t>(std::max(1, std::atoi(m[2].str().c_str())));
        }
        static const std::regex groups(
            R"(const\s+ivec3\s+workGroups\s*=\s*ivec3\s*\(\s*([0-9]+)\s*,\s*([0-9]+)\s*,\s*([0-9]+)\s*\))");
        static const std::regex render(
            R"(const\s+vec2\s+workGroupsRender\s*=\s*vec2\s*\(\s*([0-9.eE+-]+)\s*,\s*([0-9.eE+-]+)\s*\))");
        if (FindMatch(text, "const", groups, m) != std::string::npos) {
            out.fixedGroups = true;
            for (int a = 0; a < 3; a++)
                out.workGroups[a] = static_cast<uint32_t>(std::atoi(m[a + 1].str().c_str()));
        } else if (FindMatch(text, "const", render, m) != std::string::npos) {
            out.workGroupsRender[0] = static_cast<float>(std::atof(m[1].str().c_str()));
            out.workGroupsRender[1] = static_cast<float>(std::atof(m[2].str().c_str()));
        }
        std::map<std::string, int> bindings;
        {
            std::set<int> used;
            for (const SamplerDecl& smp : r.samplers)
                if (const auto fixed = options.fixedSamplerSlots.find(smp.name);
                    fixed != options.fixedSamplerSlots.end()) {
                    bindings[smp.name] = fixed->second;
                    used.insert(fixed->second);
                }
            int cursor = 0;
            for (const SamplerDecl& smp : r.samplers) {
                if (bindings.contains(smp.name))
                    continue;
                while (used.contains(cursor))
                    cursor++;
                bindings[smp.name] = cursor;
                used.insert(cursor);
            }
        }
        const std::string prelude = SharedPrelude(r, options, bindings);
        for (const UniformDecl& u : r.uniforms)
            out.uniformRegs = std::max(out.uniformRegs, u.reg + u.regs);
        const size_t sep = prelude.find('\x01');
        std::string samplerText = prelude.substr(0, sep), body = ClampSharedIndices(prelude.substr(sep + 1));
        const std::string structs = HoistStructs(body);
        std::string shadowPrelude;
        if (HasFlag(text, "SHADOW2D"))
            shadowPrelude += "#define iris_shadow2D(s, c) vec4(textureLod(s, c, 0.0))\n";
        if (HasFlag(text, "SHADOW2DLOD"))
            shadowPrelude += "#define iris_shadow2DLod(s, c, l) vec4(textureLod(s, c, l))\n";
        if (HasFlag(text, "SHADOW2DPROJ"))
            shadowPrelude += "#define iris_shadow2DProj(s, c) vec4(textureProj(s, c))\n";
        r.glsl = "#version 450\n#define PERLIN_VULKAN_GLSL 1\n" + structs + samplerText + shadowPrelude +
                 body + "\nvoid main() {\n    iris_user_main();\n}\n";
        return out;
    }
}
