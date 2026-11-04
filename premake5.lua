workspace "ReverieGUI"
    architecture "x64"
    configurations { "Debug", "Release" }
    -- startproject "ReverieGUI.Example"   -- examples甫 父电 第 林籍 秦力

project "ReverieGUI"
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"

    targetdir "Build/Bin/%{cfg.buildcfg}/%{prj.name}"
    objdir    "Build/Intermediate/%{cfg.buildcfg}/%{prj.name}"

    files
    {
        "include/**.h",
        "src/**.h",
        "src/**.cpp",
    }

    includedirs
    {
        "include",
        "Vendor",
    }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "on"

    filter "configurations:Release"
        runtime "Release"
        optimize "on"

    filter {}