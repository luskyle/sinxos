.\clean.ps1
cmake . -D__WIN32__=1
MSBuild.exe ALL_BUILD.vcxproj -t:Rebuild -p:Configuration=Debug