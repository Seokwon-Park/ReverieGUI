-- DaydreamMath 위치. 단독 빌드는 이 레포의 서브모듈을 쓴다.
-- 엔진처럼 이미 DaydreamMath가 있는 쪽은 이 파일을 include하기 전에 절대 경로로 정의해서
-- 같은 헤더가 두 벌 섞이지 않게 한다.
--   RV_DAYDREAMMATH_DIR = path.getabsolute("Daydream/Vendor/DaydreamMath")
RV_DAYDREAMMATH_DIR = RV_DAYDREAMMATH_DIR or path.join(_SCRIPT_DIR, "Vendor/DaydreamMath")

if not os.isfile(path.join(RV_DAYDREAMMATH_DIR, "DaydreamMath/Vector2.h")) then
    error("DaydreamMath not found in " .. RV_DAYDREAMMATH_DIR .. ". Run: git submodule update --init")
end

project "ReverieGUI"
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"
    characterset "Unicode"

    targetdir "Build/Bin/%{cfg.buildcfg}/%{prj.name}"
    objdir    "Build/Intermediate/%{cfg.buildcfg}/%{prj.name}"

    files
    {
        "Include/**.h",
        "Include/**.inl",
        "Source/**.h",
        "Source/**.inl",
        "Source/**.cpp",
    }

    includedirs
    {
        "Include",
        "Source",
    }

    externalincludedirs
    {
        "Vendor",
        RV_DAYDREAMMATH_DIR,
    }

    warnings "Extra"
    externalwarnings "Off"

    filter "system:windows"
        systemversion "latest"
        defines { "RV_PLATFORM_WINDOWS" }

    filter "action:vs*"
        multiprocessorcompile "On"
        conformancemode "On"
        buildoptions { "/utf-8", "/Zc:__cplusplus", "/Zc:preprocessor" }
        defines { "_CRT_SECURE_NO_WARNINGS", "NOMINMAX", "WIN32_LEAN_AND_MEAN" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "on"
        defines { "RV_DEBUG" }

    filter "configurations:Release"
        runtime "Release"
        optimize "on"
        symbols "on"
        defines { "RV_RELEASE", "NDEBUG" }

    filter {}