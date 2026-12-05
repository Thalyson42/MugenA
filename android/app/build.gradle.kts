plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// P12 (D-064): -PmugenDiag=1 builds the diagnostic APK (watchdogs, performance meter, sprite recorder, "Diagnóstico"
// screen, package suffix ".diag" so it installs next to the release app). Without it: the release build.
val mugenDiag = project.hasProperty("mugenDiag")

// the APK file is MugenA-release.apk (MugenA-diag-release.apk for the diagnostic build)
base { archivesName.set(if (mugenDiag) "MugenA-diag" else "MugenA") }

android {
    namespace = "io.github.thalyson42.mugen"
    compileSdk = 35
    ndkVersion = "27.2.12479018"

    defaultConfig {
        applicationId = "io.github.thalyson42.mugen"
        minSdk = 24
        targetSdk = 35
        // M12.2 (D-065): the release workflow passes the real version (-PmugenVersionName / -PmugenVersionCode); local and CI builds keep the defaults
        versionCode = (project.findProperty("mugenVersionCode") as String?)?.toIntOrNull() ?: 1
        versionName = (project.findProperty("mugenVersionName") as String?) ?: "0.1.0-p12"

        // D-001: arm64-v8a only, native execution.
        ndk { abiFilters += "arm64-v8a" }
        externalNativeBuild { cmake { arguments += "-DMUGEN_ANDROID_DIAG=" + (if (mugenDiag) "ON" else "OFF") } }

        buildConfigField("boolean", "MUGEN_DIAG", mugenDiag.toString())
        manifestPlaceholders["appLabel"] = if (mugenDiag) "MugenA (diag)" else "MugenA"
        if (mugenDiag) applicationIdSuffix = ".diag"
    }

    externalNativeBuild {
        cmake {
            // The repository's top-level CMakeLists.txt; its ANDROID branch is cmake/MugenAndroid.cmake.
            path = file("../../CMakeLists.txt")
            version = "3.22.1"
        }
    }

    buildFeatures { buildConfig = true }
    // P12 (D-064): the release lint pass is not part of the build yet (it will be switched on with the release checklist)
    lint { checkReleaseBuilds = false }

    sourceSets {
        // P3b (D-015): the Java side of SDL2 (SDLActivity & co.), vendored unmodified except the marked HID line.
        getByName("main").java.srcDir("../../third_party/SDL2/android-project/app/src/main/java")
        // P12 (D-064): the UI watchdog is real only in the diagnostic build; the release gets an empty stand-in
        getByName("main").java.srcDir(if (mugenDiag) "src/diag/java" else "src/nodiag/java")
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }

    // D-016: a fixed DEBUG key kept in the repo, so that every CI build is signed by the same certificate and Android
    // updates the installed app in place (a new key per run forced an uninstall, which also wipes Android/data). It is a
    // debug-only key (public password "android"): never used for release; the release key is P12 (GitHub Secrets).
    signingConfigs {
        getByName("debug") {
            storeFile = file("../debug.keystore")
            storePassword = "android"
            keyAlias = "androiddebugkey"
            keyPassword = "android"
        }
        // M12.2 (D-065): the real release key. It exists only when the four MUGEN_RELEASE_* variables are set (release workflow, or the owner's
        // shell); the key file itself is never in the repository. Without them the release type falls back to the debug key above.
        val relStore = System.getenv("MUGEN_RELEASE_KEYSTORE")
        if (relStore != null && file(relStore).isFile) {
            create("mugenRelease") {
                storeFile = file(relStore)
                storePassword = System.getenv("MUGEN_RELEASE_STORE_PASSWORD")
                keyAlias = System.getenv("MUGEN_RELEASE_KEY_ALIAS")
                keyPassword = System.getenv("MUGEN_RELEASE_KEY_PASSWORD")
            }
        }
    }

    buildTypes {
        // CI builds of the release type are signed with the fixed debug key (D-016) so they update in place; the real release
        // key (GitHub Secrets) is applied by the release workflow (P12 M12.2).
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.findByName("mugenRelease") ?: signingConfigs.getByName("debug")
        }
    }
}
