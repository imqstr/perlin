#include "host/WasmRuntime.hpp"

#include <wasmtime.h>

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string_view>

#include "client/systems/mods/NativeCode.hpp"

namespace perlin::mods {
    namespace {
        constexpr size_t kMaxArgs = 16;
        constexpr size_t kMaxResults = 4;
        constexpr int64_t kMaxMemoryBytes = 1ll << 30;
        // A second thread of macOS has 512 KiB of stack, which the calls of the host share.
        constexpr size_t kMaxGuestStack = 256 * 1024;

        template <auto Delete> struct Deleter {
            void operator()(auto* value) const {
                Delete(value);
            }
        };
        using Engine = std::unique_ptr<wasm_engine_t, Deleter<wasm_engine_delete>>;
        using Module = std::unique_ptr<wasmtime_module_t, Deleter<wasmtime_module_delete>>;
        using Store = std::unique_ptr<wasmtime_store_t, Deleter<wasmtime_store_delete>>;
        using Linker = std::unique_ptr<wasmtime_linker_t, Deleter<wasmtime_linker_delete>>;
        using Error = std::unique_ptr<wasmtime_error_t, Deleter<wasmtime_error_delete>>;
        using Trap = std::unique_ptr<wasm_trap_t, Deleter<wasm_trap_delete>>;
        using FunctionType = std::unique_ptr<wasm_functype_t, Deleter<wasm_functype_delete>>;

        struct Signature {
            std::vector<bool> params, results; // true for i64
        };

        bool integers(const wasm_valtype_vec_t& types, size_t limit, std::vector<bool>& wide) {
            if (types.size > limit) {
                return false;
            }
            for (size_t i = 0; i < types.size; ++i) {
                const wasm_valkind_t kind = wasm_valtype_kind(types.data[i]);
                if (kind != WASM_I32 && kind != WASM_I64) {
                    return false;
                }
                wide.push_back(kind == WASM_I64);
            }
            return true;
        }

        std::optional<Signature> integerSignature(const wasm_functype_t* type) {
            Signature signature;
            if (!integers(*wasm_functype_params(type), kMaxArgs, signature.params) ||
                !integers(*wasm_functype_results(type), kMaxResults, signature.results)) {
                return std::nullopt;
            }
            return signature;
        }

        uint64_t get(const wasmtime_val_raw_t& value, bool wide) {
            return wide ? static_cast<uint64_t>(value.i64) : static_cast<uint32_t>(value.i32);
        }

        void put(wasmtime_val_raw_t& value, bool wide, uint64_t bits) {
            if (wide) {
                value.i64 = static_cast<int64_t>(bits);
            } else {
                value.i32 = static_cast<int32_t>(static_cast<uint32_t>(bits));
            }
        }

        std::string take(wasm_byte_vec_t& text) {
            std::string line;
            for (const char c : std::string_view(text.data, text.size)) {
                if (c != '\0' && c != '\n' && c != ' ') {
                    line += c;
                } else if (!line.empty() && line.back() != ' ') {
                    line += ' ';
                }
            }
            wasm_byte_vec_delete(&text);
            return line.substr(0, line.find_last_not_of(' ') + 1);
        }

        std::string messageOf(const wasmtime_error_t* error) {
            wasm_byte_vec_t text;
            wasmtime_error_message(error, &text);
            return take(text);
        }

        std::string messageOf(const wasm_trap_t* trap) {
            wasmtime_trap_code_t code = 0;
            if (wasmtime_trap_code(trap, &code) && code == WASMTIME_TRAP_CODE_INTERRUPT) {
                return "interrupted";
            }
            wasm_byte_vec_t text;
            wasm_trap_message(trap, &text);
            return take(text);
        }

        std::string_view view(const wasm_name_t* name) {
            return {name->data, name->size};
        }

        Engine makeEngine() {
            wasm_config_t* config = wasm_config_new();
            wasmtime_config_strategy_set(config, WASMTIME_STRATEGY_CRANELIFT);
            wasmtime_config_epoch_interruption_set(config, true);
#if defined(__ANDROID__)
            wasmtime_config_parallel_compilation_set(config, false); // half the memory
#endif
            wasmtime_config_max_wasm_stack_set(config, kMaxGuestStack);
            wasmtime_config_wasm_memory64_set(config, true);
            wasmtime_config_wasm_threads_set(config, false);
            return Engine(wasm_engine_new_with_config(config));
        }

        Module compile(wasm_engine_t* engine, std::span<const uint8_t> wasm, std::string& error) {
            wasmtime_module_t* module = nullptr;
            if (const auto code = KeptNativeCode(wasm)) {
                // Fails after an update of the engine or on another processor.
                if (!Error(wasmtime_module_deserialize(engine, code->data(), code->size(), &module))) {
                    return Module(module);
                }
            }
            if (const Error failed{wasmtime_module_new(engine, wasm.data(), wasm.size(), &module)}) {
                error = messageOf(failed.get());
                return nullptr;
            }
            wasm_byte_vec_t code;
            if (!Error(wasmtime_module_serialize(module, &code))) {
                KeepNativeCode(wasm, {reinterpret_cast<const uint8_t*>(code.data), code.size});
                wasm_byte_vec_delete(&code);
            }
            return Module(module);
        }
    }

    struct WasmInstance::Impl {
        struct Import {
            Impl* owner = nullptr;
            HostFn fn;
            std::string label;
            Signature signature;
        };
        struct Export {
            wasmtime_func_t function{};
            std::optional<Signature> signature;
        };

        WasmInstance* self = nullptr;
        Engine engine = makeEngine();
        std::vector<std::unique_ptr<Import>> imports;
        Store store;
        std::optional<wasmtime_instance_t> instance;
        std::optional<wasmtime_memory_t> memory;
        std::map<std::string, Export, std::less<>> exports;
        std::string hostError;

        wasmtime_context_t* context() const {
            return wasmtime_store_context(store.get());
        }

        bool link(const Module& module, wasmtime_linker_t* linker, const Resolver& resolver,
                  std::string& error);
        bool instantiate(const Module& module, const wasmtime_linker_t* linker, std::string& error);
        std::optional<wasmtime_func_t> function(std::string_view name) const;
        std::string failure(Error error, Trap trap) const;

        static wasm_trap_t* callHost(void* data, wasmtime_caller_t* caller, wasmtime_val_raw_t* values,
                                     size_t) {
            auto& import = *static_cast<Import*>(data);
            Impl& impl = *import.owner;
            if (!impl.memory) {
                wasmtime_extern_t item;
                if (wasmtime_caller_export_get(caller, "memory", 6, &item) &&
                    item.kind == WASMTIME_EXTERN_MEMORY) {
                    impl.memory = item.of.memory;
                }
            }
            std::array<uint64_t, kMaxArgs> args{};
            std::array<uint64_t, kMaxResults> results{};
            const Signature& signature = import.signature;
            for (size_t i = 0; i < signature.params.size(); ++i) {
                args[i] = get(values[i], signature.params[i]);
            }
            std::string error;
            HostContext context{*impl.self, error};
            if (!import.fn(context, args.data(), static_cast<uint32_t>(signature.params.size()),
                           results.data(), static_cast<uint32_t>(signature.results.size()))) {
                impl.hostError = error.empty() ? import.label + " failed" : error;
                return wasmtime_trap_new(impl.hostError.data(), impl.hostError.size());
            }
            for (size_t i = 0; i < signature.results.size(); ++i) {
                put(values[i], signature.results[i], results[i]);
            }
            return nullptr;
        }
    };

    std::string WasmInstance::Impl::failure(Error error, Trap trap) const {
        if (!hostError.empty()) {
            return hostError;
        }
        return trap ? messageOf(trap.get()) : messageOf(error.get());
    }

    bool WasmInstance::Impl::link(const Module& module, wasmtime_linker_t* linker, const Resolver& resolver,
                                  std::string& error) {
        wasm_importtype_vec_t list;
        wasmtime_module_imports(module.get(), &list);
        const std::unique_ptr<wasm_importtype_vec_t, Deleter<wasm_importtype_vec_delete>> owned(&list);
        std::set<std::string> linked;
        for (size_t i = 0; i < list.size; ++i) {
            const std::string from(view(wasm_importtype_module(list.data[i])));
            const std::string name(view(wasm_importtype_name(list.data[i])));
            const std::string label = from + "." + name;
            if (!linked.insert(label).second) {
                continue;
            }
            const wasm_externtype_t* type = wasm_importtype_type(list.data[i]);
            if (wasm_externtype_kind(type) == WASM_EXTERN_MEMORY) {
                error = "imports its memory (" + label + "); plugins must define their own";
                return false;
            }
            if (wasm_externtype_kind(type) != WASM_EXTERN_FUNC) {
                error = "unsupported import " + label;
                return false;
            }
            const wasm_functype_t* functionType = wasm_externtype_as_functype_const(type);
            auto signature = integerSignature(functionType);
            if (!signature) {
                error = "import " + label + " has an unsupported signature";
                return false;
            }
            HostFn fn = resolver(from, name);
            if (!fn) {
                error = "unknown import " + label;
                return false;
            }
            auto& import = imports.emplace_back(
                std::make_unique<Import>(this, std::move(fn), label, std::move(*signature)));
            if (const Error failed{wasmtime_linker_define_func_unchecked(
                    linker, from.data(), from.size(), name.data(), name.size(), functionType, &callHost,
                    import.get(), nullptr)}) {
                error = "link " + label + ": " + messageOf(failed.get());
                return false;
            }
        }
        return true;
    }

    bool WasmInstance::Impl::instantiate(const Module& module, const wasmtime_linker_t* linker,
                                         std::string& error) {
        wasmtime_instance_t created;
        wasm_trap_t* trap = nullptr;
        Error failed{wasmtime_linker_instantiate(linker, context(), module.get(), &created, &trap)};
        if (Trap trapped{trap}; failed || trapped) {
            error = "instantiate: " + failure(std::move(failed), std::move(trapped));
            return false;
        }
        instance = created;
        char* name = nullptr;
        size_t length = 0;
        wasmtime_extern_t item;
        for (size_t i = 0; wasmtime_instance_export_nth(context(), &created, i, &name, &length, &item); ++i) {
            if (item.kind == WASMTIME_EXTERN_MEMORY &&
                (!memory || std::string_view(name, length) == "memory")) {
                memory = item.of.memory;
            }
            wasmtime_extern_delete(&item);
        }
        if (!memory) {
            error = "plugin does not export its memory";
            return false;
        }
        return true;
    }

    std::optional<wasmtime_func_t> WasmInstance::Impl::function(std::string_view name) const {
        wasmtime_extern_t item;
        if (!instance ||
            !wasmtime_instance_export_get(context(), &*instance, name.data(), name.size(), &item)) {
            return std::nullopt;
        }
        if (item.kind != WASMTIME_EXTERN_FUNC) {
            wasmtime_extern_delete(&item);
            return std::nullopt;
        }
        return item.of.func;
    }

    WasmInstance::WasmInstance() : impl(std::make_unique<Impl>()) {
        impl->self = this;
    }

    WasmInstance::~WasmInstance() = default;

    bool WasmInstance::Load(const uint8_t* bytes, size_t size, const Resolver& resolver, std::string& error) {
        Impl& m = *impl;
        if (!m.engine) {
            error = "could not start the WebAssembly engine";
            return false;
        }
        const Module module = compile(m.engine.get(), {bytes, size}, error);
        if (!module) {
            return false;
        }
        m.store.reset(wasmtime_store_new(m.engine.get(), nullptr, nullptr));
        wasmtime_store_limiter(m.store.get(), kMaxMemoryBytes, -1, -1, -1, -1);
        wasmtime_context_set_epoch_deadline(m.context(), 1);
        const Linker linker(wasmtime_linker_new(m.engine.get()));
        if (!m.link(module, linker.get(), resolver, error) || !m.instantiate(module, linker.get(), error)) {
            return false;
        }
        const std::unique_ptr<wasm_memorytype_t, Deleter<wasm_memorytype_delete>> type(
            wasmtime_memory_type(m.context(), &*m.memory));
        is64 = wasmtime_memorytype_is64(type.get());
        return true;
    }

    bool WasmInstance::HasExport(const char* name) const {
        return impl->function(name).has_value();
    }

    bool WasmInstance::Call(const char* name, std::initializer_list<uint64_t> args, uint64_t* result,
                            std::string& error) {
        Impl& m = *impl;
        auto known = m.exports.find(std::string_view(name));
        if (known == m.exports.end()) {
            const auto function = m.function(name);
            if (!function) {
                error = std::string("missing export ") + name;
                return false;
            }
            const FunctionType type(wasmtime_func_type(m.context(), &*function));
            known = m.exports.emplace(name, Impl::Export{*function, integerSignature(type.get())}).first;
        }
        const auto& [function, signature] = known->second;
        if (!signature || signature->params.size() != args.size()) {
            error = std::string(name) + " has the wrong signature";
            return false;
        }
        std::array<wasmtime_val_raw_t, kMaxArgs> values{};
        size_t i = 0;
        for (const uint64_t arg : args) {
            put(values[i], signature->params[i], arg);
            ++i;
        }
        m.hostError.clear();
        wasm_trap_t* trap = nullptr;
        Error failed{wasmtime_func_call_unchecked(
            m.context(), &function, values.data(),
            std::max(signature->params.size(), signature->results.size()), &trap)};
        if (Trap trapped{trap}; failed || trapped) {
            error = m.failure(std::move(failed), std::move(trapped));
            return false;
        }
        if (result) {
            *result = signature->results.empty() ? 0 : get(values[0], signature->results[0]);
        }
        return true;
    }

    uint8_t* WasmInstance::Memory(uint64_t ptr, uint64_t len) {
        if (!impl->memory) {
            return nullptr;
        }
        const uint64_t bytes = wasmtime_memory_data_size(impl->context(), &*impl->memory);
        if (ptr > bytes || len > bytes - ptr) {
            return nullptr;
        }
        return wasmtime_memory_data(impl->context(), &*impl->memory) + ptr;
    }

    void WasmInstance::Interrupt() {
        if (impl->engine) {
            wasmtime_engine_increment_epoch(impl->engine.get());
        }
    }

    std::string WasmEngineName() {
        return "Wasmtime " WASMTIME_VERSION;
    }
}
