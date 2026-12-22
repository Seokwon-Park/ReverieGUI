project "ReverieGUI.Tests"
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"
    characterset "Unicode"

    targetdir "%{wks.location}/Build/Bin/%{cfg.buildcfg}/%{prj.name}"
    objdir    "%{wks.location}/Build/Intermediate/%{cfg.buildcfg}/%{prj.name}"

    files
    {
        "Source/**.h",
        "Source/**.cpp",
    }

    includedirs
    {
        "%{wks.location}/Include",
    }

    -- ReverieGUI 공개 헤더가 DaydreamMath를 include한다
    externalincludedirs
    {
        RV_DAYDREAMMATH_DIR,
    }

    links
    {
        "ReverieGUI",
    }

    warnings "Extra"
    externalwarnings "Off"

    filter "system:windows"
        systemversion "latest"
        includedirs { "%{wks.location}/Backends/Platform/Win32", "%{wks.location}/Backends/Renderer/DX11" }
        links { "ReverieGUI.Win32", "ReverieGUI.DX11" }
        defines { "NOMINMAX", "WIN32_LEAN_AND_MEAN" }

    filter "not system:windows"
        removefiles { "Source/DX11*.cpp", "Source/Win32*.cpp" }

    filter {}
    if RV_LIMINAL_DIR then
        includedirs { "%{wks.location}/Backends/Platform/Liminal" }
        externalincludedirs { path.join(RV_LIMINAL_DIR, "Include") }
        links { "ReverieGUI.Liminal", "Liminal" }
    else
        removefiles { "Source/Liminal*.cpp" }
    end

    filter "action:vs*"
        conformancemode "On"
        buildoptions { "/utf-8", "/Zc:__cplusplus", "/Zc:preprocessor" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "on"

    filter "configurations:Release"
        runtime "Release"
        optimize "on"
        symbols "on"

    filter {}
