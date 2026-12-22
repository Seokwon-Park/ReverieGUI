workspace "ReverieGUI"
    architecture "x64"
    configurations { "Debug", "Release" }
    startproject "ReverieGUI.Example"

include "premake5.lua"
include "Backends"
if RV_LIMINAL_DIR then
    include(RV_LIMINAL_DIR)
end
include "Example"
include "Tests"
