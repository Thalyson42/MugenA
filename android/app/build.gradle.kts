import java.security.MessageDigest

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// P12 (D-064): -PmugenDiag=1 builds the diagnostic APK (watchdogs, performance meter, sprite recorder, "Diagnóstico"
// screen, package suffix ".diag" so it installs next to the release app). Without it: the release build.
// Side-by-side build for evaluating the glass HUD with real matches.
val eos = providers.gradleProperty("mugenEos").orNull == "1"
val hudTest = project.hasProperty("mugenHudTest")
val mugenDiag = project.hasProperty("mugenDiag")
val screenpackAssets = layout.buildDirectory.dir("generated/screenpack")
val stageScreenpack = tasks.register<Sync>("stageScreenpack") {
    from(rootProject.projectDir.resolve("../data/MugenA")) {
        into("screenpack")
    }
    into(screenpackAssets)
    doLast {
        val assets = destinationDir.resolve("screenpack")
        val digest = MessageDigest.getInstance("SHA-256")
        val buffer = ByteArray(64 * 1024)
        val files = assets.listFiles().orEmpty().filter { it.isFile && it.name != "espelho-revision.txt" }
        for (file in files.sortedBy { it.name }) {
            digest.update("${file.name}\u0000${file.length()}\u0000".toByteArray(Charsets.UTF_8))
            file.inputStream().use { input ->
                while (true) {
                    val length = input.read(buffer)
                    if (length < 0) break
                    digest.update(buffer, 0, length)
                }
            }
        }
        assets.resolve("espelho-revision.txt").writeText(
            digest.digest().joinToString("") { "%02x".format(it) } + "\n"
        )
    }
}

// the APK file is MugenA-release.apk (MugenA-diag-release.apk for the diagnostic build)
base { archivesName.set(if (hudTest) "MugenA-HUD" else if (mugenDiag) "MugenA-diag" else "MugenA") }

android {
    namespace = "io.github.thalyson42.mugen"
    compileSdk = 35
    ndkVersion = "27.2.12479018"

    defaultConfig {
        applicationId = "io.github.thalyson42.mugen"
        minSdk = 24
        externalNativeBuild { cmake { arguments += "-DMUGEN_EOS=" + (if (eos) "ON" else "OFF") } }
        if (eos) resValue("string", "eos_login_protocol_scheme", file("../eos/scheme").readText().trim())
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
        externalNativeBuild { cmake { arguments += "-DMUGEN_GLASS_HUD=" + (if (hudTest) "ON" else "OFF") } }
        if (hudTest) {
            applicationIdSuffix = ".glasshud"
            manifestPlaceholders["appLabel"] = "MugenA HUD"
        }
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
        getByName("main").java.srcDir(if (eos) "src/eos" else "src/lan")
        // P3b (D-015): the Java side of SDL2 (SDLActivity & co.), vendored unmodified except the marked HID line.
        getByName("main").java.srcDir("../../third_party/SDL2/android-project/app/src/main/java")
        // M12.3 (D-066): generated licenses.txt
        getByName("main").assets.srcDir(layout.buildDirectory.dir("generated/licenses"))
        getByName("main").assets.srcDir(screenpackAssets)
        // P12 (D-064): the UI watchdog is real only in the diagnostic build; the release gets an empty stand-in
        getByName("main").java.srcDir(if (mugenDiag) "src/diag/java" else "src/nodiag/java")
    }

    compileOptions {
        isCoreLibraryDesugaringEnabled = eos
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

// M12.3 (D-066): the text of every third-party license, put together at build time from THIRD-PARTY-NOTICES.md and the license
// files of third_party/, and packaged as assets/licenses.txt (shown by the "Sobre" screen).
val repoRoot = rootProject.projectDir.parentFile
val licenseSources = listOf(
    "third_party/SDL2/LICENSE.txt" to "SDL2", "third_party/sdl12-compat/LICENSE.txt" to "sdl12-compat",
    "third_party/SDL_mixer/COPYING" to "SDL_mixer", "third_party/SDL_ttf/COPYING" to "SDL_ttf", "third_party/SDL_gfx/LICENSE" to "SDL_gfx",
    "third_party/freetype/FTL.TXT" to "FreeType (FTL)", "third_party/mpg123/LICENSE" to "mpg123 (LGPL 2.1)",
    "third_party/libogg/COPYING" to "libogg", "third_party/libvorbis/COPYING" to "libvorbis", "third_party/libresample/LICENSE-BSD.txt" to "libresample",
    "third_party/lua-5.1.4/COPYRIGHT" to "Lua", "third_party/libpng-1.2.38/LICENSE" to "libpng", "third_party/glew-1.5.4/LICENSE.txt" to "GLEW",
    "third_party/cgltf-1.14/LICENSE" to "cgltf",
)
val generateLicenses = tasks.register("generateLicenses") {
    val out = layout.buildDirectory.file("generated/licenses/licenses.txt")
    val extra = listOf(File(repoRoot, "THIRD-PARTY-NOTICES.md"), File(repoRoot, "third_party/minizip-0.15/unzip.h"), File(repoRoot, "third_party/stb/stb_image.h"))
    inputs.files(licenseSources.map { File(repoRoot, it.first) }, extra)
    outputs.file(out)
    doLast {
        val sb = StringBuilder()
        sb.append(File(repoRoot, "THIRD-PARTY-NOTICES.md").readText(Charsets.UTF_8))
        for ((path, name) in licenseSources) {
            sb.append("\n\n================================================================\n").append(name).append("  (").append(path).append(")\n================================================================\n")
            sb.append(File(repoRoot, path).readText(Charsets.ISO_8859_1))
        }
        sb.append("\n\n================================================================\nminizip / unzip 0.15  (third_party/minizip-0.15/unzip.h)\n================================================================\n")
        sb.append(File(repoRoot, "third_party/minizip-0.15/unzip.h").readLines(Charsets.ISO_8859_1).take(46).joinToString("\n"))
        sb.append("\n\n================================================================\nstb_image 2.30  (third_party/stb/stb_image.h, end of file)\n================================================================\n")
        sb.append(File(repoRoot, "third_party/stb/stb_image.h").readLines(Charsets.ISO_8859_1).takeLast(48).joinToString("\n"))
        val f = out.get().asFile
        f.parentFile.mkdirs()
        f.writeText(sb.toString(), Charsets.UTF_8)
    }
}
tasks.named("preBuild") { dependsOn(generateLicenses, stageScreenpack) }

if (eos) {
    dependencies {
        implementation(files("../eos/eos.aar"))
        coreLibraryDesugaring("com.android.tools:desugar_jdk_libs:2.1.5")
        implementation("androidx.appcompat:appcompat:1.5.1")
        implementation("androidx.constraintlayout:constraintlayout:2.1.4")
        implementation("androidx.security:security-crypto:1.0.0")
        implementation("androidx.browser:browser:1.4.0")
        implementation("androidx.webkit:webkit:1.7.0")
    }
}
