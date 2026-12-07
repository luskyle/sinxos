function delete_file{
    param(
        $file
    )

    if([System.IO.File]::Exists($file)) {
        Remove-Item $file
    }
}

function delete_path{
    param(
        $path
    )

    if([System.IO.Directory]::Exists($path)) {
        Remove-Item -Path $path -Recurse
    }
}

Remove-Item * -Recurse -Include "*.vcxproj"
Remove-Item * -Recurse -Include "*.vcxproj.filters"
Remove-Item * -Recurse -Include "CMakeFiles"
Remove-Item * -Recurse -Include "cmake_install.cmake"
Remove-Item * -Recurse -Include "*.dir"
Remove-Item * -Recurse -Include "Release"

delete_path "CMakeFiles"
delete_path "Release"
delete_path "x64"

delete_file "CMakeCache.txt"
delete_file "config.h"
delete_file "rlottie.pc"
delete_file "rlottie.sln"
delete_file "rlottieConfig.cmake"
delete_file "rlottieConfigVersion.cmake"
delete_file "rlottieTargets.cmake"