set_xmakever("3.0.0")
add_rules("mode.release", "mode.debug")

add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

option("with_mod")
    set_default(true)
    set_showmenu(true)
    set_description("Build the LeviLamina client mod DLL")
option_end()

option("ll_sdk")
    set_default("fallback")
    set_showmenu(true)
    set_values("fallback", "package")
    set_description("LL SDK route: fallback (local headers + DLL import lib) or package")
option_end()

option("ll_src")
    set_default("../LightweightHud/vendor/LeviLamina")
    set_showmenu(true)
    set_description("LeviLamina source checkout used for headers (fallback route)")
option_end()

option("target_type")
    set_default("client")
    set_showmenu(true)
    set_values("server", "client")
option_end()

if has_config("with_mod") then
    if get_config("ll_sdk") == "package" then
        add_requires("levilamina 26.60.8", {configs = {target_type = "client"}})
    else
        add_requires("entt v4.0.0")
        add_requires("nlohmann_json v3.12.0")
        add_requires("expected-lite v0.8.0")
        add_requires("fmt 11.2.0")
        add_requires("gsl v4.2.0")
        add_requires("glm 1.0.1")
        add_requires("leveldb 1.23")
        add_requires("magic_enum v0.9.7")
        add_requires("rapidjson 2025.02.05")
        add_requires("type_safe v0.2.4")
        add_requires("pcg_cpp v1.0.0")
        add_requires("pfr 2.1.1")
        add_requires("symbolprovider v1.3.0")
        add_requires("parallel-hashmap v2.0.0")
        add_requires("concurrentqueue v1.0.4")
        add_requires("stb 2025.03.14")
        add_requires("ctre 3.8.1")
        add_requires("demangler v17.0.7")
        add_requires("bedrockdata v26.60.5-client.16")
        add_requires("prelink")
    end
    add_requires("levibuildscript")
end

-- LeviLamina client mod DLL.
if has_config("with_mod") then
target("LootBeams")
    set_kind("shared")
    set_languages("c++20")
    add_rules("@levibuildscript/linkrule")
    add_rules("@levibuildscript/modpacker", {
        modName = "LootBeams",
        modFile = "LootBeams.dll",
        modVersion = "1.0.0",
        modPlatform = "client"
    })
    add_files("src/*.cpp")
    add_includedirs("src")
    if get_config("ll_sdk") == "package" then
        add_packages("levilamina")
    else
        add_includedirs(path.join(get_config("ll_src"), "src"))
        add_includedirs(path.join(get_config("ll_src"), "src-client"))
        add_packages(
            "entt", "nlohmann_json", "expected-lite", "fmt", "gsl", "glm", "leveldb",
            "magic_enum", "rapidjson", "type_safe", "pcg_cpp", "pfr",
            "symbolprovider", "parallel-hashmap", "concurrentqueue", "stb",
            "ctre", "demangler", "bedrockdata", "prelink"
        )
        add_linkdirs("sdk")
        add_links("LeviLamina")
        add_defines("ENTT_PACKED_PAGE=128", "ENTT_SPARSE_PAGE=4096", "ENTT_NO_MIXIN")
        add_defines("FMT_USE_FULL_CACHE_DRAGONBOX=1")
    end
    set_symbols("debug")
    if is_plat("windows") then
        set_toolchains("clang-cl")
        set_runtimes("MD")
        add_defines("NOMINMAX", "UNICODE", "_HAS_CXX23=1", "LL_PLAT_C")
        add_cxflags("/utf-8")
    end
end
