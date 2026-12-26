#include "client/systems/attachable/RenderController.hpp"
#include "util/Log.hpp"
#include "util/Strings.hpp"

namespace perlin::entity {
    using Json = json::Value;
    using molang::Expr;
    using molang::Value;

    namespace {
        const std::string& nameOf(const Value& reference, std::string& buffer) {
            if (!reference.isString)
                return buffer = "default";
            buffer.assign(reference.s, reference.s.find('.') + 1);
            for (char& c : buffer)
                c = str::AsciiLower(c);
            return buffer;
        }
    }

    ResourceName::ResourceName(ExprPtr reference) : expression(std::move(reference)) {
        if (!expression)
            return;
        const molang::Traits& t = expression->GetTraits();
        if (t.readsVariables || t.writesVariables || t.readsQueries || t.readsContext || t.readsArrays ||
            t.random || t.entityAccess || t.readsAnimationState)
            return;
        molang::Scope scope;
        nameOf(expression->Eval(scope), fixed.emplace());
    }

    const std::string& ResourceName::read(molang::Scope& scope, std::string& buffer) const {
        return fixed ? *fixed : nameOf(expression ? expression->Eval(scope) : Value{}, buffer);
    }

    ExprPtr ParseExpression(const Json& v) {
        if (v.IsString())
            return Expr::Parse(v.StringOrEmpty());
        if (v.IsNumber())
            return Expr::Constant(v.NumberOr());
        if (v.IsBool())
            return Expr::Constant(v.BoolOr() ? 1.0 : 0.0);
        return nullptr;
    }

    std::vector<ExprPtr> ParseScript(const Json* lines, std::string_view owner) {
        // The library stops at 64 KiB, which the scripts of a player can pass.
        static constexpr molang::CompileOptions kOptions{.maxSourceLength = 4 << 20};
        std::string joined;
        if (lines && lines->IsArray())
            for (const Json& line : lines->ArrayOrEmpty())
                joined += line.StringOrEmpty() + "\n";
        if (joined.empty())
            return {};
        std::vector<ExprPtr> script{Expr::Parse(joined, kOptions)};
        if (script[0]->Ok())
            return script;
        Log("entity", "script of {}: {}", owner, script[0]->Error());
        script.clear();
        for (const Json& line : lines->ArrayOrEmpty())
            script.push_back(Expr::Parse(line.StringOrEmpty(), kOptions));
        return script;
    }

    void ParseRenderControllers(const Json& doc, RenderControllers& out) {
        const Json* list = doc.Find("render_controllers");
        if (!list || !list->IsObject())
            return;
        for (const auto& [id, def] : list->ObjectOrEmpty()) {
            RenderControllerDef rc;
            if (const Json* g = def.Find("geometry"); g && g->IsString())
                rc.geometry = Expr::Parse(g->StringOrEmpty());
            if (const Json* t = def.Find("textures"); t && t->IsArray())
                for (const Json& e : t->ArrayOrEmpty())
                    if (e.IsString())
                        rc.textures.push_back(Expr::Parse(e.StringOrEmpty()));
            if (const Json* arrays = def.Find("arrays"); arrays && arrays->IsObject()) {
                auto table = std::make_shared<molang::ArrayTable>();
                for (const auto& [kind, group] : arrays->ObjectOrEmpty())
                    if (group.IsObject())
                        for (const auto& [name, values] : group.ObjectOrEmpty())
                            if (values.IsArray())
                                for (const Json& v : values.ArrayOrEmpty())
                                    (*table)[str::Lower(name)].push_back(
                                        Value::Str(str::Lower(v.StringOr(""))));
                rc.arrays = std::move(table);
            }
            if (const Json* parts = def.Find("part_visibility"); parts && parts->IsArray())
                for (const Json& entry : parts->ArrayOrEmpty())
                    if (entry.IsObject())
                        for (const auto& [pattern, expr] : entry.ObjectOrEmpty())
                            rc.parts.push_back({str::Lower(pattern), ParseExpression(expr)});
            if (const Json* il = def.Find("ignore_lighting"); il && il->IsBool())
                rc.ignoreLighting = il->BoolOr();
            if (const Json* lm = def.Find("light_color_multiplier"); lm && lm->IsNumber())
                rc.lightMultiplier = static_cast<float>(lm->NumberOr());
            else if (lm && lm->IsString())
                rc.lightMultiplierExpr = ParseExpression(*lm);
            const auto readRgba = [&](const char* key, ExprPtr* out, bool& has) {
                const Json* c = def.Find(key);
                if (!c || !c->IsObject())
                    return;
                has = true;
                static const char* kKeys[4] = {"r", "g", "b", "a"};
                for (int i = 0; i < 4; i++)
                    if (const Json* v = c->Find(kKeys[i]))
                        out[i] = ParseExpression(*v);
            };
            readRgba("overlay_color", rc.overlay, rc.hasOverlay);
            readRgba("is_hurt_color", rc.hurtColor, rc.hasHurtColor);
            readRgba("on_fire_color", rc.fireColor, rc.hasFireColor);
            if (const Json* uv = def.Find("uv_anim"); uv && uv->IsObject()) {
                const auto pair = [&](const char* key, ExprPtr* out) {
                    if (const Json* a = uv->Find(key); a && a->IsArray())
                        for (size_t i = 0; i < 2 && i < a->ArrayOrEmpty().size(); i++)
                            out[i] = ParseExpression(a->ArrayOrEmpty()[i]);
                };
                pair("offset", rc.uvOffset);
                pair("scale", rc.uvScale);
                rc.hasUvAnim = true;
            }
            if (const Json* c = def.Find("color"); c && c->IsObject()) {
                rc.hasColor = true;
                static const char* kKeys[4] = {"r", "g", "b", "a"};
                for (int i = 0; i < 4; i++)
                    if (const Json* v = c->Find(kKeys[i]))
                        rc.color[i] = ParseExpression(*v);
            }
            if (const Json* m = def.Find("materials"); m && m->IsArray())
                for (const Json& e : m->ArrayOrEmpty())
                    if (e.IsObject())
                        for (const auto& [k, v] : e.ObjectOrEmpty()) {
                            rc.materials.push_back({str::Lower(k), ParseExpression(v)});
                            const std::string mat = str::Lower(v.StringOr(""));
                            if (mat.contains("alpha") || mat.contains("translucent") ||
                                mat.contains("spectator") || mat.contains("ghost"))
                                rc.translucent = true;
                        }
            out[id] = std::move(rc);
        }
    }
}
