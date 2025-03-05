project "sigil_test"
   kind "ConsoleApp"
   language "C++"
   cppdialect "C++20"
   staticruntime "on"

   buildoptions { "-Wvarargs", "-Wall", "-Wno-deprecated-declarations" }

   files 
   {
      "../../src/test-sigil/**.cpp",
   }

   includedirs
   {
      "../../src/test-sigil/",
      "../../src/sigil/",        -- remove later
      "../../src/include/",
   }

   links
   { 
        "sigil"
   }

   targetdir ("../../bin/")
   objdir ("../../bin/build/" .. outputdir) 

   filter "system:windows"
      systemversion "latest"
   
   filter "system:macosx"
      defines { "_CRT_SECURE_NO_WARNINGS" }
      buildoptions { "-fdeclspec", "-fPIC", "-Wno-format-security" }

   filter "configurations:debug"
      defines { "CRD_DEBUG_BUILD" }
      runtime "Debug"
      symbols "On"
      targetsuffix "-d"

   filter "configurations:release"
      defines { "CRD_RELEASE_BUILD" }
      runtime "Release"
      optimize "On"
      symbols "On"
      targetsuffix "-r"

   filter "configurations:dist"
      defines { "CRD_DIST_BUILD" }
      runtime "Release"
      optimize "On"
      symbols "Off"