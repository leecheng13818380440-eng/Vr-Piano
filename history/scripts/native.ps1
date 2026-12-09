$ErrorActionPreference='Stop'
$root=$PWD.Path.Replace('\','/')
$d='D:\CodexHome\visualizations\2026\12\09\01a25a23-8068-70e3-bb07-b7dfc60e166c\work'
Set-Location XrSamples/XrPassthrough/Projects/Android
& "$d/android-ndk-r25c/ndk-build.cmd" -j6 APP_ABI=arm64-v8a APP_PLATFORM=android-26 APP_STL=c++_static "APP_CPPFLAGS=-fexceptions -DPIARNO_INPUT_TEST" "NDK_MODULE_PATH=$root" "NDK_OUT=$d/obj" "NDK_LIBS_OUT=$d/libs" *> "$d/compile.log"
exit $LASTEXITCODE

