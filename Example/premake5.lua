-- 같은 예제를 창 백엔드마다 하나씩 만든다. ReverieGUI.Example.Liminal은 옆에 Liminal이 있을 때만 있다.
local function ExampleProject(_name)
    project(_name)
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
end

ExampleProject("ReverieGUI.Example")

if RV_LIMINAL_DIR and os.istarget("windows") then    -- 렌더러가 아직 DX11뿐이다
    ExampleProject("ReverieGUI.Example.Liminal")
        defines { "RV_EXAMPLE_LIMINAL" }
        includedirs { "%{wks.location}/Backends/Platform/Liminal" }
        externalincludedirs { path.join(RV_LIMINAL_DIR, "Include") }
        links { "ReverieGUI.Liminal", "Liminal" }
end
