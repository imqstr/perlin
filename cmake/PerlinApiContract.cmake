# Verify the generated declarations required by the client before compiling plugins.
function(perlin_check_api_contract sdk)
    set(types_path "${sdk}/sdk/perlin/gen/abi_types.hpp")
    set(spec_path "${sdk}/sdk/perlin/gen/abi_spec.hpp")
    if(NOT EXISTS "${types_path}" OR NOT EXISTS "${spec_path}")
        message(FATAL_ERROR "Perlin requires the generated perlin-api SDK headers in ${sdk}")
    endif()
    # Reconfigure if an externally selected checkout changes these headers.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${types_path}" "${spec_path}")
    file(READ "${types_path}" types)
    file(READ "${spec_path}" spec)
    set(missing "")
    string(REGEX MATCH "kApiRevision[ \t]*=[ \t]*([0-9]+)" revision "${types}")
    if(NOT revision OR CMAKE_MATCH_1 LESS 14)
        list(APPEND missing "API revision >= 14")
    endif()
    foreach(type IN ITEMS
        AsyncWork
        TerrainMaterial
        MovementTuning
        WidgetPatch
        PluginService
        PluginServiceEntry
        PluginProfile
        ServiceRemoveRequest
        ServiceListRequest
        ServiceListResponse
        PluginProfileEnableRequest
        RuntimeAsset
        RuntimeAssetsReplaceRequest
        RuntimeAssetsListResponse
        AudioVoiceData
        AudioVoiceControl
        AudioVoiceSeekRequest
        AudioVoiceStopRequest
        AudioVoiceListResponse
        AudioMixerGetResponse
        AudioMixerSetRequest
        ScreenReplacement
        EventScreenReplace
        ScreenReplaceListResponse
        VirtualSection
        VirtualChunkRemoveRequest
        LocalActorTransform
        LocalActorVariableSetRequest
        LocalActorVariableRemoveRequest
        HudLayout
        ItemPhysicsData
        HurtColorData
        HudTransform
        HotbarSelectionData)
        string(REGEX MATCH "struct[ \t]+${type}[ \t]*[{]" declared "${types}")
        if(NOT declared)
            list(APPEND missing "${type}")
        endif()
    endforeach()
    string(REGEX MATCH "enum class[ \t]+ScreenRoute[ \t]*:[ \t]*uint8_t[ \t]*[{]" route "${types}")
    if(NOT route)
        list(APPEND missing "ScreenRoute")
    endif()
    # Check the fixed wire IDs and generated typed op definitions. A bare
    # enum declaration is insufficient for the typed plugin dispatcher.
    foreach(entry IN ITEMS
        "AsyncFramesSet=0x9100"
        "TerrainMaterialsSet=0x9200"
        "ServicePublish=0x8200"
        "ServiceRemove=0x8201"
        "ServiceList=0x8202"
        "PluginProfileGet=0x8203"
        "PluginProfileReset=0x8204"
        "PluginReloadSelf=0x8205"
        "PluginProfileEnable=0x8206"
        "RuntimeAssetsReplace=0x8210"
        "RuntimeAssetsList=0x8211"
        "AudioVoiceStart=0x8220"
        "AudioVoiceUpdate=0x8221"
        "AudioVoiceSeek=0x8222"
        "AudioVoiceStop=0x8223"
        "AudioVoiceList=0x8224"
        "AudioMixerGet=0x8225"
        "AudioMixerSet=0x8226"
        "ScreenReplace=0x8230"
        "ScreenReplaceList=0x8231"
        "ScreenCloseCustom=0x8232"
        "VirtualSectionSet=0x8240"
        "VirtualChunkRemove=0x8241"
        "LocalActorMove=0x8250"
        "LocalActorVariableSet=0x8251"
        "LocalActorVariableRemove=0x8252"
        "PostEffectGet=0x8260"
        "PostEffectAvailable=0x8261"
        "HudLayoutGet=0x9203"
        "ItemPhysicsOverride=0x10B6"
        "HurtColorOverride=0x10B7"
        "HudElementTransform=0x10B8"
        "HotbarSelectionOverride=0x10B9")
        string(REPLACE "=" ";" fields "${entry}")
        list(GET fields 0 name)
        list(GET fields 1 id)
        string(REGEX MATCH "${name}[ \t]*=[ \t]*${id}[ \t]*," opcode "${spec}")
        string(FIND "${spec}" "struct OpSpec<Op::${name}>" typed)
        if(NOT opcode OR typed EQUAL -1)
            list(APPEND missing "Op::${name} (${id})")
        endif()
    endforeach()
    string(REGEX MATCH "ScreenReplaceFrame[ \t]*=[ \t]*80[ \t]*," screen_event "${spec}")
    string(FIND "${spec}" "struct EventSpec<Event::ScreenReplaceFrame>" typed_event)
    if(NOT screen_event OR typed_event EQUAL -1)
        list(APPEND missing "Event::ScreenReplaceFrame (80)")
    endif()
    if(missing)
        list(JOIN missing ", " details)
        message(FATAL_ERROR
            "Perlin API SDK is incomplete or incompatible: ${details}. "
            "Update perlin-api to the complete revision-14 SDK, "
            "or select a compatible checkout using PERLIN_API_SOURCE_DIR / PERLIN_API_TAG. "
            "The generated SDK at ${sdk} cannot compile this client.")
    endif()
endfunction()
