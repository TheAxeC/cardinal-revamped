-- premake5.lua
workspace "Cardinal"
   architecture "x64"
   configurations { "debug", "release", "dist" }
   startproject "cardinal"

   flags
   {
      "MultiProcessorCompile"
   }

bindirloc = "../../"
outputdir = "%{cfg.buildcfg}-%{cfg.system}-%{cfg.architecture}"

group "core"
   include "cardinal.lua"
   -- include "sigil.lua"
   include "wren.lua"
group ""

group "tools"
	include "tests-cardinal.lua"
   -- include "tests-sigil.lua"
   include "tests-wren.lua"
group ""