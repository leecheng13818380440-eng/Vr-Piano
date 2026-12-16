param([Parameter(Mandatory)][string]$Ndk,[string]$BuildDir="$PSScriptRoot/build",[switch]$SkipNative)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$root=(Resolve-Path "$PSScriptRoot/..").Path.Replace('\','/')
$x="$root/XrSamples/XrPassthrough"
$sdk=$env:ANDROID_HOME
$bt="$sdk/build-tools/36.0.0"
$api="$sdk/platforms/android-37.0/android.jar"
New-Item -ItemType Directory -Force $BuildDir | Out-Null
$d=(Resolve-Path $BuildDir).Path
if (!$SkipNative) {
  Push-Location "$x/Projects/Android"
  try {
    & "$Ndk/ndk-build.cmd" -B -j4 APP_ABI=arm64-v8a APP_PLATFORM=android-26 APP_STL=c++_static "APP_CPPFLAGS=-fexceptions -DPIARNO_INPUT_TEST" "NDK_MODULE_PATH=$root" "NDK_OUT=$d/obj" "NDK_LIBS_OUT=$d/libs"
  } finally { Pop-Location }
}
$stage="$d/stage"
New-Item -ItemType Directory -Force "$stage/lib/arm64-v8a","$d/classes" | Out-Null
$src=(Get-ChildItem "$x/java/com/oculus/*.java").FullName
& "$PSScriptRoot/Pair.ps1" -BuildDir $d
$src += "$d/PairId.java"
javac -encoding UTF-8 -source 8 -target 8 -classpath $api -d "$d/classes" $src
jar cf "$d/app.jar" -C "$d/classes" .
& "$bt/d8.bat" --min-api 26 --lib $api --output $stage "$d/app.jar"
& "$bt/aapt2.exe" link -I $api --manifest "$x/Projects/Android/AndroidManifest.xml" --rename-manifest-package org.piarno.midicheck --min-sdk-version 26 --target-sdk-version 32 -o "$d/base.apk"
Copy-Item "$d/libs/arm64-v8a/*.so" "$stage/lib/arm64-v8a" -Force
jar uf "$d/base.apk" -C $stage classes.dex -C $stage lib -C $x assets
# Store the optional performance uncompressed so Android can map it directly.
# One pass avoids copying the entire APK again for each performance.
$rawAssets = @()
foreach ($asset in @('study105','moon81','mariage') + @(57,51,90,82,106,23,107,109,137,10,11,7,8,15,33,91,94,115 | ForEach-Object { "piece$_" })) {
  if (Test-Path "$d/assets/$asset.bin") {
    $rawAssets += @('-C', $d, "assets/$asset.bin")
  }
}
if ($rawAssets.Count) { jar u0f "$d/base.apk" @rawAssets }
& "$bt/zipalign.exe" -f -p 4 "$d/base.apk" "$d/aligned.apk"
if (!(Test-Path "$d/debug.jks")) {
  keytool -genkeypair -keystore "$d/debug.jks" -storepass android -keypass android -alias debug -keyalg RSA -keysize 2048 -validity 3650 -dname "CN=piARno local debug"
}
& "$bt/apksigner.bat" sign --ks "$d/debug.jks" --ks-pass pass:android --out "$d/piARno-MIDI-Quest2.apk" "$d/aligned.apk"
& "$bt/apksigner.bat" verify --verbose "$d/piARno-MIDI-Quest2.apk"
